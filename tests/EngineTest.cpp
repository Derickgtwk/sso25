// Offline test of the Lowrey engine (no JUCE needed):
//   g++ -O2 -std=c++17 -pthread -ISource tests/EngineTest.cpp -o engine_test && ./engine_test out_dir
// Checks tuning, octave locking, foldback and the cost of full polyphony, then renders demo WAVs.

#include "dsp/LowreyEngine.h"
#include "leslie/LeslieEngine.h"
#include "UiNoteQueue.h"
#include <atomic>
#include <random>
#include <thread>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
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

static void writeWavStereo (const std::string& path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { std::printf ("cannot write %s\n", path.c_str()); return; }
    const uint32_t n = (uint32_t) l.size(), sr = (uint32_t) SR, dataBytes = n * 4;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 (sr); w32 (sr * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    auto q = [] (float s) { return (uint16_t) (int16_t) (int) std::lround (std::clamp (s, -1.0f, 1.0f) * 32767.0f); };
    for (uint32_t i = 0; i < n; ++i) { w16 (q (l[i])); w16 (q (r[i])); }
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
        std::vector<float> t0, t12, t60, l0, l12, p0, p12;
        for (int i = 0; i < (int) SR; ++i) { g.tick (1.0); l0.push_back (g.lamp[0]); l12.push_back (g.lamp[12]); p0.push_back (g.squareForMidi (36)); p12.push_back (g.squareForMidi (48)); t0.push_back (g.sq[0]); t12.push_back (g.sq[12]); t60.push_back (g.sq[60]); }
        const double f0 = measureFreq (t0), f60 = measureFreq (t60), f12 = measureFreq (t12);
        CHECK (std::fabs (f0 - 65.406) < 0.05, "tone 0 (C2) = %.3f Hz (65.406 expected)", f0);
        CHECK (std::fabs (f12 - 130.81) < 0.1, "tone 12 (C3) = %.3f Hz (130.81 expected)", f12);
        CHECK (std::fabs (f60 - 2093.0) < 0.5, "tone 60 (C7) = %.2f Hz (2093.0 expected)", f60);

        // locking: C2 is the next flip-flop down from C3, so every fall of C2 must coincide with an edge of C3. The pedals' stages switch on a
        // fall; those of the manuals when the plates of the one above rise, read on the lamps because the contacts round that rise
        auto crossings = [] (const std::vector<float>& low, const std::vector<float>& high, bool highRises)
        {
            auto fall = [] (const std::vector<float>& v, size_t i) { return v[i - 1] > 0 && v[i] <= 0; };
            auto rise = [] (const std::vector<float>& v, size_t i) { return v[i - 1] <= 0 && v[i] > 0; };
            std::pair<int, int> r { 0, 0 };   // falls of the low tone, and those with no edge of the high one within two samples
            for (size_t i = 4; i + 4 < low.size(); ++i)
                if (fall (low, i))
                {
                    bool met = false;
                    for (size_t j = i - 2; j <= i + 2; ++j) met = met || (highRises ? rise (high, j) : fall (high, j));
                    ++r.first; r.second += met ? 0 : 1;
                }
            return r;
        };
        const auto manuals = crossings (l0, l12, true), pedals = crossings (p0, p12, false);
        CHECK (manuals.first > 60 && manuals.second == 0, "C2 falls on the rises of C3 (octave-locked dividers), %d of %d mismatched", manuals.second, manuals.first);
        CHECK (pedals.first > 60 && pedals.second == 0, "the pedals' C2 falls on the falls of C3, %d of %d mismatched", pedals.second, pedals.first);
    }

    // ------------------------------------------------ waveforms: V1 cosine-cap pulse, slow-rise divider wave
    {
        ToneGenerator g; g.prepare (SR);
        std::vector<float> v1, dv; v1.reserve ((size_t) SR); dv.reserve ((size_t) SR);
        std::vector<float> bass; bass.reserve ((size_t) SR);
        for (int i = 0; i < (int) SR; ++i) { g.tick (1.0); v1.push_back (g.sq[60]); dv.push_back (g.squareForMidi (84)); bass.push_back (g.squareForMidi (36)); }   // the pedals' divider waves
        auto amp = [] (const std::vector<float>& x, double f)
        {
            const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
            for (float v : x) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
            return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / x.size();
        };
        const double c7 = 2093.0, c6 = 1046.5;
        const double r1 = amp (v1, 2 * c7) / amp (v1, c7), r2 = amp (dv, 2 * c6) / amp (dv, c6), r3 = amp (dv, 3 * c6) / amp (dv, c6);
        std::printf ("info: V1 C7 h2/h1 %.3f; divider C6 h2/h1 %.3f, h3/h1 %.3f\n", r1, r2, r3);
        CHECK (r1 > 0.3, "V1 pulse carries a strong second harmonic (for the DBLR)");
        const double r15 = amp (v1, 5 * c7) / amp (v1, c7);
        std::printf ("info: V1 C7 h5/h1 %.3f\n", r15);
        CHECK (r15 < 0.08, "V1 class-C cosine cap: upper harmonics fall off (h5/h1 %.3f, the old 30 %% pulse had 0.16)", r15);
        // same level as the dividers: the V1 differs in shape only (owner, 2026-12-04)
        auto rms = [] (const std::vector<float>& x) { double e = 0; for (float v : x) e += (double) v * v; return std::sqrt (e / (double) x.size()); };
        const double levelDb = 20.0 * std::log10 (rms (v1) / rms (dv));
        std::printf ("info: V1 C7 RMS against divider C6: %+.2f dB\n", levelDb);
        CHECK (std::abs (levelDb) < 0.5, "V1 tones have the same RMS as the divider tones (%+.2f dB)", levelDb);
        const double r4 = amp (dv, 4 * c6) / amp (dv, c6);
        std::printf ("info: divider C6 h4/h1 %.3f\n", r4);
        // DSO scope capture of a 1st divider (2026-12-06): h2 -17, h4 -20 dB
        CHECK (r2 > 0.10 && r2 < 0.16 && r4 > 0.08 && r4 < 0.15, "dividers: even harmonics of the measured 1st divider (h2 about -18 dB, h4 about -18 dB)");
        CHECK (r3 > 0.2, "dividers keep strong odd harmonics");
        double mean = 0; for (float v : dv) mean += v; mean /= (double) dv.size();
        CHECK (std::fabs (mean) < 0.002, "divider wave has no DC (mean %.4f)", mean);

        // the asymmetry does not fade down the chain (DSO 3rd divider: h2 -18, h3 -10, h4 -19 dB)
        const double c2 = 65.406;
        const double b2 = amp (bass, 2 * c2) / amp (bass, c2), b3 = amp (bass, 3 * c2) / amp (bass, c2), b4 = amp (bass, 4 * c2) / amp (bass, c2);
        std::printf ("info: divider C2 h2/h1 %.3f, h3/h1 %.3f, h4/h1 %.3f\n", b2, b3, b4);
        CHECK (b2 > 0.08 && b2 < 0.16 && b4 > 0.08 && b4 < 0.16, "lower dividers keep the measured asymmetry: C2 h2 and h4 about -19 dB");
        CHECK (b3 > 0.25, "C2 keeps a strong third harmonic (about -10 dB)");
        CHECK (b3 > 2.0 * std::max (b2, b4) && r3 > 1.5 * std::max (r2, r4), "the third harmonic stays in front of the second and fourth");
        const size_t whole = (size_t) std::lround (65.0 * SR / c2); // 65 whole cycles, so a part cycle does not count as DC
        double bmean = 0; for (size_t i = 0; i < whole; ++i) bmean += bass[i]; bmean /= (double) whole;
        CHECK (std::fabs (bmean) < 0.002, "C2 divider wave has no DC (mean %.4f)", bmean);
    }

    // ------------------------------------------------ the Lincolnwood's dividers from their circuit (TubeDividers.h)
    {
        struct Tone { double h2, h3, mean, level; };
        auto measure = [&] (int output, int tone)   // output: 0 the contacts, 1 the lamps, 2 the lamps of the 4', 3 the pedals' wave, from the Heritage
        {
            ToneGenerator g; g.prepare (SR);
            const double f = 65.406391 * std::pow (2.0, tone / 12.0);
            std::complex<double> h[4] {}; double mean = 0.0, level = 0.0;
            const int len = (int) SR;
            for (int i = 0; i < len; ++i)
            {
                g.tick (1.0);
                const double x = output == 3 ? g.squareForMidi (36 + tone) : output == 2 ? g.lamp4[tone] : output == 1 ? g.lamp[tone] : g.sq[tone], w = 1.0 - std::cos (2.0 * 3.141592653589793 * i / len);
                mean += x * w / len; level += x * x / len;
                for (int k = 1; k < 4; ++k) h[k] += x * w * std::polar (1.0, -2.0 * 3.141592653589793 * f * k * i / SR);
            }
            return Tone { 20.0 * std::log10 (std::abs (h[2]) / std::abs (h[1])), 20.0 * std::log10 (std::abs (h[3]) / std::abs (h[1])), mean, std::sqrt (level) };
        };
        // the second harmonic in the simulation: C2..C6 (5th to 1st divider), then G#2..G#5 (4th to 1st; other networks). The 4' does not reach the lowest octave.
        struct { int tone; double lamp, lamp4, contact; } const simulated[] = {
            { 0, -38, 0, -29 }, { 12, -38, -20, -25 }, { 24, -36, -33, -19 }, { 36, -32, -36, -20 }, { 48, -22, -20, -13 },
            { 8, -38, 0, -25 }, { 20, -40, -17, -27 }, { 32, -42, -27, -23 }, { 44, -26, -19, -14 } };
        // within 4 dB, or as good as gone in both
        auto near = [] (double is, double was) { return was == 0.0 || std::fabs (is - was) < 4.0 || (is < -28.0 && was < -26.0); };
        bool fits = true, same = true, noDc = true;
        for (const auto& s : simulated)
        {
            const Tone was = measure (3, s.tone), contact = measure (0, s.tone), lamp = measure (1, s.tone), lamp4 = measure (2, s.tone);
            std::printf ("info: tube divider, tone %d: h2 on the lamps %.1f dB (simulated %.0f), on the 4' lamps %.1f (%.0f), on the contacts %.1f (%.0f), from the Heritage %.1f\n",
                         s.tone, lamp.h2, s.lamp, lamp4.h2, s.lamp4, contact.h2, s.contact, was.h2);
            if (! near (lamp.h2, s.lamp) || ! near (lamp4.h2, s.lamp4) || ! near (contact.h2, s.contact)) fits = false;
            if (std::fabs (lamp.h3 + 10.0) > 1.0 || std::fabs (contact.h3 + 11.0) > 2.0 || lamp4.h3 > -9.0 || lamp4.h3 < -18.0) fits = false;
            for (const Tone& t : { lamp, lamp4, contact })
            {
                if (std::fabs (20.0 * std::log10 (t.level / was.level)) > 0.1) same = false;
                if (std::fabs (t.mean) > 0.002) noDc = false;
            }
        }
        CHECK (fits, "Tube dividers: the second and third harmonics of the simulation, on the lamps, on those of the 4' and on the contacts");
        CHECK (same && noDc, "Tube dividers: each tone at the level of the pedals' wave, no DC");
        double worst = 0.0;
        for (double x = 0.0; x <= 30.0; x += 0.0137) worst = std::max (worst, std::fabs ((double) tubes::decay ((float) x) - std::exp (-x)));
        CHECK (worst < 3.0e-6, "Tube dividers: the quick exponential (off by %.1e)", worst);
    }

    // ------------------------------------------------ the H25R's optical limiter (LampLimiter.h)
    {
        // a chord of many tabs, or one key of one: the level (RMS) after a second
        auto level = [&] (bool many, bool limiter, float drive)
        {
            auto e = std::make_unique<Engine>(); Settings s; s.limiter = limiter; s.driveDb = drive;
            if (many) { for (int v = 0; v < 16; ++v) s.voice[kVoiceSwellBase + v] = 1.0f; } else s.voice[kVoiceSwellBase + 5] = 1.0f;
            e->setSettings (s); e->prepare (SR);
            if (many) for (int k : { 24, 28, 31, 36 }) e->noteOn (Engine::kUpper, k); else e->noteOn (Engine::kUpper, 31);
            std::vector<float> x ((size_t) SR * 2); e->render (x.data(), (int) x.size());
            double p = 0; for (size_t i = (size_t) SR; i < x.size(); ++i) p += x[i] * x[i];
            return 10.0 * std::log10 (p / SR);
        };
        const double alone = level (false, true, 0.0f) - level (false, false, 0.0f), heldBack = level (true, true, 0.0f) - level (true, false, 0.0f);
        const double driven = level (true, true, 12.0f) - level (true, true, 0.0f);
        std::printf ("info: limiter: one key %+.2f dB, every Swell tab %+.1f dB, then Drive 12 %+.1f dB\n", alone, heldBack, driven);
        CHECK (std::fabs (alone) < 0.1, "Limiter: a single tab is left alone");
        CHECK (heldBack < -2.0, "Limiter: a full registration is held");
        CHECK (driven > 1.0, "Limiter: Drive comes after it and is not held back");

        // the gain by itself: steady on a low note, back to one afterwards, and the same with the switch moved while it works: no step
        LampLimiter l; l.setOn (true); l.prepare (SR);
        float low = 1.0f, high = 0.0f, step = 0.0f, before = 1.0f;
        for (int i = 0; i < 6 * (int) SR; ++i)
        {
            if (i == 2 * (int) SR) l.setOn (false);
            if (i == 3 * (int) SR) l.setOn (true);
            const float g = l.next (i < 4 * (int) SR ? 2.0f * (float) std::sin (2.0 * 3.141592653589793 * 32.7 * i / SR) : 0.0f);
            if (i > (int) SR && i < 2 * (int) SR) { low = std::min (low, g); high = std::max (high, g); }
            step = std::max (step, std::fabs (g - before)); before = g;
        }
        CHECK (low > 0.1f && high < 0.5f && 20.0 * std::log10 (high / low) < 0.3, "Limiter: steady under a held 33 Hz (gain %.3f to %.3f)", low, high);
        CHECK (step < 0.01f && before > 0.8f, "Limiter: no step, also when switched, and it lets go (largest step %.4f, %.2f after 2 s)", step, before);
    }

    // ------------------------------------------------ the H25R's dividers (its service manual, Dwg. 1 and 2, simulated): the rise takes the same time at any pitch
    {
        auto even = [&] (int model, int tone, double& third, double& mean, double& level)
        {
            ToneGenerator g; g.setModel (model); g.prepare (SR);
            const double f = 65.406391 * std::pow (2.0, tone / 12.0);
            std::complex<double> h[4] {}; mean = level = 0.0;
            const int len = (int) SR;
            for (int i = 0; i < len; ++i)
            {
                g.tick (1.0);
                const double x = g.sq[tone], w = 1.0 - std::cos (2.0 * 3.141592653589793 * i / len);
                mean += x * w / len; level += x * x / len;
                for (int k = 1; k < 4; ++k) h[k] += x * w * std::polar (1.0, -2.0 * 3.141592653589793 * f * k * i / SR);
            }
            level = std::sqrt (level);
            third = 20.0 * std::log10 (std::abs (h[3]) / std::abs (h[1]));
            return 20.0 * std::log10 (std::abs (h[2]) / std::abs (h[1]));
        };
        const double simulated[6] = { -53.7, -47.7, -41.6, -35.5, -29.8, -20.1 };   // second harmonic behind the key's gate, C2 (6th divider) to C7 (1st)
        double last = -100.0; bool fits = true, falls = true, odd = true, noDc = true, sameLevel = true;
        for (int c = 0; c < 6; ++c)
        {
            double h3, mean, level, lh3, lmean, llevel;
            const double h2 = even (GenH25R, 12 * c, h3, mean, level);
            even (GenLincolnwood, 12 * std::min (c, 4), lh3, lmean, llevel);   // C7 is a master there
            std::printf ("info: H25R divider C%d: h2 %.1f dB, h3 %.1f dB, mean %+.4f, level %.3f (Lincolnwood %.3f)\n", c + 2, h2, h3, mean, level, llevel);
            if (std::fabs (h2 - simulated[c]) > 5.0) fits = false;
            if (h2 <= last) falls = false;
            if (h3 < -14.0 || h3 > -9.0) odd = false;
            if (std::fabs (mean) > 0.003) noDc = false;
            if (std::fabs (20.0 * std::log10 (level / llevel)) > 0.7) sameLevel = false;
            last = h2;
        }
        CHECK (fits, "H25R dividers: the second harmonic is within 5 dB of the simulated circuit's on every C");
        CHECK (falls, "H25R dividers: the lower the tone, the weaker its second harmonic");
        CHECK (odd, "H25R dividers: the third harmonic stays about 10 dB down");
        CHECK (noDc && sameLevel, "H25R dividers: no DC, and as loud as the Lincolnwood's");

        // its masters: high for 28.5 % of the cycle, and the same swing as the dividers
        bool wave = true, level = true;
        for (int tone : { 61, 72 })   // C#7, C8
        {
            double h3, mean, loud;
            const double h2 = even (GenH25R, tone, h3, mean, loud);
            std::printf ("info: H25R master %d: h2 %.1f dB, h3 %.1f dB, mean %+.4f, level %.3f\n", tone, h2, h3, mean, loud);
            if (std::fabs (h2 + 4.2) > 1.0 || std::fabs (h3 + 14.7) > 2.5) wave = false;
            if (std::fabs (mean) > 0.003 || loud < 0.78 || loud > 0.92) level = false;
        }
        CHECK (wave, "H25R masters: second and third harmonics of the simulated oscillator");
        CHECK (level, "H25R masters: no DC, and the level of a pulse with the dividers' swing");
    }

    // ------------------------------------------------ foldback and doubler coils
    {
        auto mf = [] (int key, Footage f) { return mapFootage (key, f); };
        const int F5 = 77 - kBaseMidi, Bb5 = 82 - kBaseMidi, B5 = 83 - kBaseMidi, E6 = 88 - kBaseMidi, F6 = 89 - kBaseMidi, B6 = 95 - kBaseMidi, C7 = 96 - kBaseMidi;
        CHECK (mf (0, F16).tone == 0 && mf (0, F16).octShift == 1, "16' on the lowest key repeats one octave up");
        CHECK (mf (11, F16).octShift == 1 && mf (12, F16).octShift == 0, "16' repeats on C2..B2 only");
        bool eightOk = true;
        for (int k = 0; k < kNumKeys; ++k) { auto m = mf (k, F8); if (m.tone != k || m.coil != NoCoil || m.octShift != 0) eightOk = false; }
        CHECK (eightOk, "8' never folds: key k always sounds tone k");
        CHECK (mf (E6, F4).coil == NoCoil && mf (F6, F4).coil == Coil3400, "4' switches to the DBLR at F (E6 direct, F6 through the 3400 coil)");
        CHECK (mf (F6, F4).tone == F6 + 12 - 12 && mf (F6, F4).octShift == 0, "4' on F6: V1 F6 doubled, sounds F7 (correct octave)");
        CHECK (mf (C7, F4).coil == Coil3400 && mf (C7, F4).tone == 60, "4' on C7 uses V1 C7 through the 3400 coil");
        CHECK (mf (F5 - 1, F2).coil == NoCoil && mf (F5, F2).coil == Coil3400, "2' switches to the DBLR at F (E5 direct, F5 through the 3400 coil)");
        CHECK (mf (Bb5, F2).coil == Coil3400 && mf (B5, F2).coil == Coil4800 && mf (E6, F2).coil == Coil4800, "2': F..A# on the 3400 coil, B..E on the 4800 coil");
        CHECK (mf (F5, F2).octShift == 0 && mf (F6, F2).octShift == -1 && mf (F6, F2).tone == mf (F5, F2).tone, "2' from F6 repeats F5..C6 (second repetition from F)");
        CHECK (mf (C7, F2).coil == Coil3400 && mf (C7, F2).tone == 60 && mf (B6, F2).coil == Coil3400 && mf (E6, F2).coil == Coil4800, "2' group 7 (F6..C7) goes back to the 3400 coil; group 6 (B5..E6) stays on 4800");
    }

    // ------------------------------------------------ flute collector groups
    {
        bool covered = true;
        for (int f = 0; f < kNumFootages; ++f) for (int k = 0; k < kNumKeys; ++k) if (fluteGroupOfKey ((Footage) f, k) < 0) covered = false;
        CHECK (covered, "every key of every footage belongs to a flute group");
        CHECK (fluteGroupOfKey (F16, 64 - 36) == 0 && fluteGroupOfKey (F16, 65 - 36) == 1 && fluteGroupOfKey (F16, 96 - 36) == 4, "16': C2-E4 group 1, F4 starts group 2, C7 in group 5");
        CHECK (fluteGroupOfKey (F8, 58 - 36) == 0 && fluteGroupOfKey (F8, 59 - 36) == 1 && fluteGroupOfKey (F8, 89 - 36) == 6, "8': C2-A#3 group 1, B3 starts group 2, F6 starts group 7");
        CHECK (fluteGroupOfKey (F513, 94 - 36) == 7 && fluteGroupOfKey (F223, 94 - 36) == 8, "A#6-C7: group 8 on 5 1/3', group 9 (2 2/3' only) on 2 2/3'");
        bool sameAsQuint = true;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const auto q = mapFootage (k, F513), t = mapFootage (k, F223);
            if (q.tone != t.tone || q.octShift != t.octShift || q.coil != NoCoil) sameAsQuint = false;
        }
        CHECK (sameAsQuint, "Tone Color (5 1/3'-2 2/3' tab) is keyed from the Quint's tones on every key; the Quint never uses the coils");
        // Dwg. 5A: its tab sends the top collectors to the doubler coils
        bool toneColorCoils = true;
        for (int k = 0; k < kNumKeys; ++k)
        {
            const int midi = k + kBaseMidi;
            const Coil want = midi < 82 ? NoCoil : (midi >= 88 && midi <= 93) ? Coil4800 : Coil3400;
            if (mapFootage (k, F223).coil != want) toneColorCoils = false;
        }
        CHECK (toneColorCoils, "Tone Color: no coil up to A5; A#5..D#6 on 3400, E6..A6 on 4800, A#6..C7 (repeat) on 3400");

        // Nazard 2 2/3' (true pitch, GAK25H, 2026-12-18): +19 while the bank lasts (to A5), then the coils like the 2'
        const int A5 = 81 - kBaseMidi, Bb5 = 82 - kBaseMidi, Eb6 = 87 - kBaseMidi, E6 = 88 - kBaseMidi, A6 = 93 - kBaseMidi, Bb6 = 94 - kBaseMidi, C7 = 96 - kBaseMidi;
        bool nazardDirect = true;
        for (int k = 0; k <= A5; ++k) { const auto m = mapFootage (k, FNazard); if (m.tone != k + 19 || m.coil != NoCoil || m.octShift != 0) nazardDirect = false; }
        CHECK (nazardDirect, "Nazard: keys C2..A5 sound tone key + 19 (true 2 2/3'), no foldback");
        bool nazardCoils = true;
        for (int k = Bb5; k <= A6; ++k)
        {
            const auto m = mapFootage (k, FNazard);
            const Coil want = k <= Eb6 ? Coil3400 : Coil4800;
            if (m.tone != k + 19 - 12 || m.coil != want || m.octShift != 0) nazardCoils = false;
        }
        CHECK (nazardCoils, "Nazard: A#5..D#6 double masters F6..A#6 on 3400, E6..A6 double B6..E7 on 4800 (right octave)");
        bool nazardRepeat = true;
        for (int k = Bb6; k <= C7; ++k)
        {
            const auto m = mapFootage (k, FNazard);
            if (m.tone != k + 19 - 24 || m.coil != Coil3400 || m.octShift != -1) nazardRepeat = false;
        }
        CHECK (nazardRepeat, "Nazard: A#6..C7 repeat an octave down, back on the 3400 coil");
        bool coilGroups = true;
        for (int k = Bb5; k <= C7; ++k)
        {
            const int g = fluteGroupOfKey (FNazard, k);
            const float fc = kFluteGroups[GenLincolnwood][FNazard].g[g].fc;
            if (fc != (mapFootage (k, FNazard).coil == Coil4800 ? 4800.0f : 3400.0f)) coilGroups = false;
        }
        CHECK (coilGroups && fluteGroupOfKey (FNazard, E6) == 7, "Nazard: groups 7-9 (A#5-D#6, E6-A6, A#6-C7) sit on their coil's figure (3400, 4800, 3400)");
    }

    // ------------------------------------------------ the H25R's generator and its two Tibias (2026-12-30), keys from C1 = 0
    {
        // the pitch a key sounds, in half steps over key 0's 8': the tone, and an octave more through a coil
        auto sounds = [] (int g, int k, Footage f) { const auto m = mapFootage (k, f, g); return m.tone + (m.coil != NoCoil ? 12 : 0); };
        bool range = true, whole = true, folds = true, silent = true, coils = true, linc = true, ninth = true;
        for (int g = 0; g < kNumGenerators; ++g)
            for (int f = 0; f < kNumFootages; ++f)
                for (int k = 0; k < kNumKeys; ++k)
                {
                    const auto m = mapFootage (k, (Footage) f, g);
                    if (m.tone == kSilentTone) { if (g != GenH25R || f != F135 || k < 57) range = false; continue; }
                    if (m.tone < 0 || m.tone >= tonesOf (g) || (m.coil != NoCoil && m.tone < firstMasterOf (g))) range = false;
                    if (fluteGroupOfKey ((Footage) f, k, g) < 0) range = false;
                    if (f != F223 && sounds (g, k, (Footage) f) != k + kFootageOffset[f] + 12 * m.octShift) range = false;
                }
        CHECK (range, "Both generators: every key on a tone they have, coils on masters only, in a flute group, at the pitch its map says");
        for (int k = 0; k < kNumKeys; ++k)
        {
            if (sounds (GenH25R, k, F8) != k || sounds (GenH25R, k, F4) != k + 12 || mapFootage (k, F4, GenH25R).coil != NoCoil) whole = false;
            if (sounds (GenH25R, k, F2) != k + 24 || (mapFootage (k, F2, GenH25R).coil != NoCoil) != (k >= 49)) folds = false;
            if (sounds (GenH25R, k, F1) != k + 36 - (k >= 49 ? 12 : 0) || (mapFootage (k, F1, GenH25R).coil != NoCoil) != (k >= 37)) folds = false;
            if ((mapFootage (k, F135, GenH25R).tone == kSilentTone) != (k > 56)) silent = false;
            for (Footage f : { F1, F135, F113 })
            {
                const auto m = mapFootage (k, f);
                if (m.coil != NoCoil && kFluteGroups[GenLincolnwood][f].g[fluteGroupOfKey (f, k)].fc != (m.coil == Coil3400 ? 3400.0f : 4800.0f)) coils = false;
            }
            for (Footage f : { F2, F1, F135 })
            {
                const auto m = mapFootage (k, f, GenH25R);
                const int grp = fluteGroupOfKey (f, k, GenH25R);
                if (m.coil != NoCoil && kFluteGroups[GenH25R][f].g[grp].fc != (m.coil == CoilLow ? 4800.0f : 6800.0f)) coils = false;
            }
            const int one = k + 36 - (k >= 53 ? 24 : k >= 41 ? 12 : 0), third = k + 28 - (k >= 49 ? 12 : 0);
            if (sounds (GenLincolnwood, k, F1) != one || sounds (GenLincolnwood, k, F135) != third) linc = false;
            if (sounds (GenLincolnwood, k, F113) != k + 31 - (k >= 58 ? 24 : k >= 46 ? 12 : 0) || sounds (GenH25R, k, F113) != k + 31 - (k >= 54 ? 12 : 0)) ninth = false;
        }
        CHECK (whole, "H25R: 8' and 4' never fold back and never use a coil");
        CHECK (folds, "H25R: 2' through the coils from C#5; 1' from C#4, an octave down from C#5 (Lowrey's key names)");
        CHECK (silent, "H25R: Tibia 1 3/5' has no contact on the top four keys");
        CHECK (coils, "Tibia 1' and 1 3/5': the keys the coils play sit in the groups of their coil, on both generators");
        bool logic = true;
        for (int k = 0; k < kNumKeys; ++k)
        {
            auto rung = [] (Footage f, int key) { return kFluteGroups[GenLincolnwood][f].g[fluteGroupOfKey (f, key)].filter; };
            if (mapFootage (k, F1).coil == NoCoil && rung (F1, k) != rung (F2, k) + 2) logic = false;
            if (mapFootage (k, F135).coil == NoCoil && rung (F135, k) != rung (F2, k + 4)) logic = false;
            if (mapFootage (k, F113).coil == NoCoil && rung (F113, k) != rung (FNazard, k) + 2) logic = false;
        }
        CHECK (logic, "Lincolnwood: 1' in the 2's groups a step-pair up, 1 3/5' on the 2's figure for the same pitch, 1 1/3' in the Nazard's groups a step-pair up");
        CHECK (ninth, "Tibia 1 1/3': two octaves and a fifth up, folding back where each generator and its coils end");
        CHECK (linc, "Lincolnwood: 1' folds back at F4 and F5, 1 3/5' at C#5, as far as its tones and coils go");
        CHECK (fluteGroupOfKey (F16, 11, GenH25R) == 0 && mapFootage (11, F16, GenH25R).octShift == 1 && mapFootage (12, F16, GenH25R).octShift == 0, "H25R: 16' repeats on the lowest octave only");

        auto goertzel = [] (const std::vector<float>& x, double f)
        {
            const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
            for (float v : x) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
            return std::sqrt (std::max (0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / x.size();
        };
        for (int g = 0; g < kNumGenerators; ++g)
            for (int v : { kVoiceTibia135, kVoiceTibia1, kVoiceTibia113, kVoiceGreatTibia223, kVoiceGreatTibia2 })
            {
                const Footage f = kVoices[v].comps[0].foot;
                const bool great = kVoices[v].manual == Lower;
                const char* name = v == kVoiceTibia1 ? "Tibia 1'" : v == kVoiceTibia135 ? "Tibia 1 3/5'" : v == kVoiceTibia113 ? "Tibia 1 1/3'" : v == kVoiceGreatTibia2 ? "Great Tibia 2'" : "Great Tibia 2 2/3'";
                double lo = 1e9, hi = 0; bool pitch = true;
                for (int k = 0; k < kNumKeys; k += 3)
                {
                    auto e = std::make_unique<Engine>(); Settings s; s.generator = g; s.voice[v] = 1.0f; s.swellVolFull = s.greatVolFull = true; s.brillianceFull = true;
                    e->setSettings (s); e->prepare (SR); e->noteOn (great ? Engine::kLower : Engine::kUpper, k);
                    std::vector<float> x ((size_t) (SR * 0.25)); e->render (x.data(), (int) x.size());
                    x.erase (x.begin(), x.begin() + 4800);
                    if (mapFootage (k, f, g).tone == kSilentTone) { for (float y : x) if (std::fabs (y) > 1.0e-5f) pitch = false; continue; }
                    const double hz = 65.4064 * std::pow (2.0, sounds (g, k, f) / 12.0), a = goertzel (x, hz);
                    lo = std::min (lo, a); hi = std::max (hi, a);
                    // the 2 2/3' has only the 4800 coil there (Dwg. 4): the top keys' second harmonic lies past it, and the fundamental comes through
                    if (g == GenH25R && f == FNazard && k > 57) continue;
                    if (a < goertzel (x, hz * 0.5) || a < goertzel (x, hz * 2.0)) pitch = false;
                }
                std::printf ("info: %s on generator %d: levels %.1f dB apart over the keys\n", name, g, 20 * std::log10 (hi / lo));
                CHECK (pitch && lo > 1.0e-4, "%s sounds at its written pitch on generator %d", name, g);
            }

        // Piano (H25R Dwg. 2): the three filters against the network solved by hand at a few frequencies (dB against 60 Hz),
        // then its decay, a new strike by another key, the ring after the key and the silence with the tab up
        {
            const double want[][2] = { { 100, -1.6 }, { 400, -9.8 }, { 800, -12.5 }, { 1200, -7.3 }, { 1500, -23.8 }, { 2000, -16.0 } };
            auto gainAt = [] (double hz)
            {
                Piano p; p.prepare (SR); double a = 0, b = 0;
                for (int i = 0; i < (int) SR; ++i)
                {
                    if (i % 800 == 0) p.strike();   // held fully open
                    const double w = 2 * 3.141592653589793 * hz * i / SR, y = p.process ((float) std::sin (w));
                    if (i >= (int) SR / 2) { a += y * std::cos (w); b += y * std::sin (w); }
                }
                return 10 * std::log10 (a * a + b * b);
            };
            const double low = gainAt (60); bool shape = true;
            for (auto& w : want) if (std::fabs (gainAt (w[0]) - low - w[1]) > 0.6) shape = false;
            CHECK (shape, "Piano: its three filters as the drawing's network");

            auto e = std::make_unique<Engine>(); Settings s; s.voice[kVoicePiano] = 1.0f;
            e->setSettings (s); e->prepare (SR);
            auto rms = [&] (double secs)
            {
                std::vector<float> x ((size_t) (SR * secs)); e->render (x.data(), (int) x.size());
                double q = 0; const size_t from = x.size() - (size_t) (SR * 0.05);
                for (size_t i = from; i < x.size(); ++i) q += x[i] * x[i];
                return std::sqrt (q / (SR * 0.05));
            };
            e->noteOn (Engine::kUpper, 24);
            const double struck = rms (0.1), after1 = rms (0.9), after3 = rms (2.0);
            e->noteOn (Engine::kUpper, 31);
            const double again = rms (0.1);
            e->noteOff (Engine::kUpper, 24); e->noteOff (Engine::kUpper, 31);
            const double rings = rms (0.2);
            std::printf ("info: Piano: struck %.4f, 1 s %.4f, 3 s %.6f, struck again %.4f, 0.2 s after the keys %.4f\n", struck, after1, after3, again, rings);
            CHECK (struck > 0.01 && after1 < 0.6 * struck && after1 > 0.1 * struck && after3 < 0.01 * struck, "Piano dies away under a held key, in under 3 s");
            CHECK (again > 0.7 * struck && rings > 0.1 * struck, "Piano: a new key strikes the whole chord again, and the notes ring on after the keys");
        }

        // changed under a held chord: no click, and afterwards the same as an engine that had it from the start
        {
            auto run = [&] (int before, int after)
            {
                auto e = std::make_unique<Engine>(); Settings s; s.generator = before; s.voice[12] = 1.0f; s.swellVolFull = true;
                e->setSettings (s); e->prepare (SR); e->noteOn (Engine::kUpper, 24);
                std::vector<float> x ((size_t) SR);
                for (int i = 0; i + 64 <= (int) x.size(); i += 64) { if (i >= SR / 2) s.generator = after; e->setSettings (s); e->render (x.data() + i, 64); }
                return x;
            };
            auto step = [] (const std::vector<float>& x, int a, int b) { float m = 0; for (int i = a; i < b; ++i) m = std::max (m, std::fabs (x[(size_t) i + 1] - x[(size_t) i])); return m; };
            const auto x = run (GenLincolnwood, GenH25R), y = run (GenH25R, GenH25R);
            const int h = (int) SR / 2;
            const float at = step (x, h, h + 2400), steady = std::max (step (x, h - 2400, h), step (y, h, h + 2400));
            double a = 0, b = 0; for (int i = h + 9600; i < 2 * h - 64; ++i) { a += x[(size_t) i] * x[(size_t) i]; b += y[(size_t) i] * y[(size_t) i]; }
            std::printf ("info: generator changed under a note: largest step %.4f, steady %.4f; level against the H25R from the start %.2f dB\n", at, steady, 10 * std::log10 (a / b));
            CHECK (at < steady * 1.3f, "Generator: no click when it changes under a held note");
            CHECK (std::fabs (10 * std::log10 (a / b)) < 0.1, "Generator: after the change the H25R plays as from the start");
        }
    }

    // ------------------------------------------------ the doubler really plays the octave
    {
        auto goertzel = [] (const std::vector<float>& x, double f)
        {
            const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
            for (float v : x) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
            return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / x.size();
        };
        auto renderKey = [] (int key)
        {
            Engine e; e.prepare (SR); Settings s; s.voice[13] = 1.0f; /* String 4' */ s.swellVolFull = true; s.brillianceFull = true; e.setSettings (s);
            e.noteOn (Engine::kUpper, key);
            std::vector<float> x ((size_t) SR); e.render (x.data(), (int) x.size());
            return std::vector<float> (x.begin() + 4800, x.end());
        };
        const auto f6 = renderKey (89 - kBaseMidi);
        const double fund = goertzel (f6, 1396.9), oct = goertzel (f6, 2793.8);
        CHECK (oct > 2.0 * fund, "String 4' on F6 through the 3400 coil: F7 (%.4f) dominates F6 (%.4f)", oct, fund);
        CHECK (oct > 8.0 * fund, "String 4' on F6: the coupled coil pair keeps F6 more than 18 dB under F7 (GAK25H double-tuned doubler)");
        auto rms = [] (const std::vector<float>& x) { double a = 0; for (float v : x) a += v * v; return std::sqrt (a / x.size()); };
        const double rE = rms (renderKey (88 - kBaseMidi)), rF = rms (f6);
        std::printf ("info: String 4' level E6 (direct V1) %.4f, F6 (DBLR) %.4f\n", rE, rF);
        CHECK (rF > 0.4 * rE && rF < 2.5 * rE, "DBLR level is in the same range as the note below it");

        // the coil tone goes through the flute low-pass groups too (owner rule, 2026-12-01)
        auto renderFlute = [] (int voice, int key)
        {
            Engine e; e.prepare (SR); Settings s; s.voice[voice] = 1.0f; s.swellVolFull = true; s.brillianceFull = true; e.setSettings (s);
            e.noteOn (Engine::kUpper, key);
            std::vector<float> x ((size_t) SR); e.render (x.data(), (int) x.size());
            return std::vector<float> (x.begin() + 4800, x.end());
        };
        const auto fl6 = renderFlute (12 /* Flute 4' */, 89 - kBaseMidi);
        const double flE = rms (renderFlute (12, 88 - kBaseMidi)), flF = rms (fl6);
        std::printf ("info: Flute 4' level E6 (direct V1) %.4f, F6 (DBLR + flute LP) %.4f\n", flE, flF);
        std::printf ("info: Flute 4' F6 spectrum: F6 %.4f, F7 %.4f\n", goertzel (fl6, 1396.9), goertzel (fl6, 2793.8));
        CHECK (goertzel (fl6, 2793.8) > 1.0 * goertzel (fl6, 1396.9), "Flute 4' on F6: the coil tone reaches the flute group and the octave dominates");
        CHECK (flF > 0.25 * flE && flF < 2.5 * flE, "Flute 4' DBLR level is in the same range as the note below it");
        const auto p6 = renderFlute (15 /* Piccolo 2' */, 83 - kBaseMidi);
        const double pB = rms (p6), pBb = rms (renderFlute (15, 82 - kBaseMidi));
        std::printf ("info: Piccolo 2' level A#5 (3400 coil) %.4f, B5 (4800 coil) %.4f\n", pBb, pB);
        CHECK (pB > 0.0005 && pBb > 0.0005, "Piccolo 2' sounds on both coils");

        // Kinura 8' (GAK25H Dwg. 2, 2026-12-19): the 8' + 2' collectors through L2, a band-pass near 4.1 kHz.
        // Against Clarinet 8' (the bare 8' collector in the string amp), on C4 (261.6 Hz) the 15th harmonic
        // (3924 Hz) must gain at least 12 dB on the 3rd (785 Hz), and the fundamental must drop below the 3rd.
        const auto kc4 = renderFlute (kVoiceKinura, 60 - kBaseMidi), cc4 = renderFlute (7 /* Clarinet 8' */, 60 - kBaseMidi);
        const double k1 = goertzel (kc4, 261.63), k3 = goertzel (kc4, 784.9), k15 = goertzel (kc4, 3924.4);
        const double c3 = goertzel (cc4, 784.9), c15 = goertzel (cc4, 3924.4);
        const double lift = 20.0 * std::log10 ((k15 / k3) / (c15 / c3));
        std::printf ("info: Kinura 8' C4: 1st %.5f, 3rd %.5f, 15th %.5f; 15th over 3rd vs Clarinet 8': %+.1f dB\n", k1, k3, k15, lift);
        CHECK (lift > 12.0 && k1 < k3, "Kinura 8': the coil lifts the harmonics near 4.1 kHz over the low ones");
    }

    // ------------------------------------------------ Automatic Orchestra (Dwg. 4)
    {
        auto fired = [] (int melody, std::initializer_list<int> chord)
        {
            Engine e; e.prepare (SR); Settings s; s.voice[5] = 1.0f; s.aocOn = true; e.setSettings (s);
            for (int k : chord) e.noteOn (Engine::kLower, k);
            e.noteOn (Engine::kUpper, melody);
            std::vector<float> x (2400); e.render (x.data(), (int) x.size());
            std::vector<int> on; for (int k = 0; k < 61; ++k) if (k != melody && e.firingLevel (k) > 0.2f) on.push_back (k);
            return on;
        };
        // C major on the lower manual (C2 E2 G2 = Lowrey C1 E1 G1), melody C5 (key 36)
        CHECK ((fired (36, { 0, 4, 7 }) == std::vector<int> { 28, 31 }), "AOC: melody C adds E and G, 3 to 11 semitones below it");
        CHECK ((fired (60, { 0, 4, 7 }) == std::vector<int> { 52, 55 }), "AOC: the top upper key, C6 (Lowrey), still gets harmony");
        CHECK (fired (36, { 10, 11 }).empty(), "AOC: chord tones 1 or 2 semitones below the melody are left out (DSO text)");
        CHECK ((fired (36, { 9 }) == std::vector<int> { 33 }), "AOC: a tone 3 semitones below the melody is added");
        CHECK ((fired (36, { 1 }) == std::vector<int> { 25 }), "AOC: a tone 11 semitones below the melody is added");

        // the MX-1's Open Harmony, its checkout chart (p. 93): the lower C held, every upper key over four octaves, on the three organs
        for (int organ : { (int) GenLincolnwood, (int) GenH25R, (int) GenMX1 })
        {
            bool open = true, close = true;
            for (int plays = 0; plays < 3; ++plays)
                for (int melody = organ == GenMX1 ? 12 : 24; melody <= 48; ++melody)
                    for (bool opened : { false, true })
                    {
                        Engine e; e.prepare (SR); Settings s; s.voice[5] = 1.0f; s.aocOn = true; s.aocOpen = opened; s.aocPlays = plays;
                        s.generator = organ; s.diodeKeying = organ != GenLincolnwood; s.keyingMX1 = organ == GenMX1; e.setSettings (s);
                        e.noteOn (Engine::kLower, 12); e.noteOn (Engine::kUpper, melody);
                        std::vector<float> x (2400); e.render (x.data(), (int) x.size());
                        const int above = melody % 12;   // semitones over a C
                        int wanted = opened ? (above == 0 ? -1 : above <= 5 ? melody - above - 12 : melody - above) : above >= 3 ? melody - above : -1;
                        if (organ != GenMX1 && ! opened && wanted < 17) wanted = -1;   // the tube organs' lowest bar
                        bool right = true;
                        for (int k = 0; k < 61; ++k)
                            if (k != melody) right = right && (e.upperKeyLevel (k) > 0.05f) == (k == wanted && plays != 1) && e.symphonizerKey (k) == (k == wanted && plays != 0);
                        right = right && e.symphonizerKey (melody);
                        (opened ? open : close) = (opened ? open : close) && right;
                    }
            CHECK (open, "AOC Open Harmony, organ %d: the MX-1's chart, on the tabs, the Symphonizer or both", organ);
            CHECK (close, "AOC Close, organ %d: 3 to 11 semitones below, on the tabs, the Symphonizer or both", organ);
        }
        CHECK ((fired (24, { 5, 9, 12 }) == std::vector<int> { 17, 21 }), "AOC: melody C3 (Lowrey) reaches down to F2");
        CHECK (fired (23, { 5, 9, 12 }).empty(), "AOC: no harmony below C3 (Lowrey) on the upper manual");
        CHECK (fired (36, { 40, 44, 47 }).empty(), "AOC: lower keys above C4 (Lowrey) are not read");
    }

    // ------------------------------------------------ Golden Harp (GAK25H Dwg. 10, 2026-12-19)
    {
        // C major held on the lower manual; the footswitch held for 2 s at Slow. Records the time each
        // firing point first passes 0.2.
        auto sweep = [] (bool fast, std::initializer_list<int> chord, double releaseAt, std::vector<double>& firstOn)
        {
            Engine e; e.prepare (SR); Settings s; s.voice[5] = 1.0f; s.harpSpeed = fast ? 1.0f : 0.0f; e.setSettings (s);
            for (int k : chord) e.noteOn (Engine::kLower, k);
            firstOn.assign (61, -1.0);
            std::vector<float> x (48);
            e.setHarpSwitch (true);
            float endLevel = 0.0f;
            for (int b = 0; b < 2000; ++b)   // 2 s
            {
                if (b * 48 / SR >= releaseAt) e.setHarpSwitch (false);
                e.render (x.data(), (int) x.size());
                for (int k = 0; k < 61; ++k)
                    if (firstOn[k] < 0.0 && e.firingLevel (k) > 0.2f) firstOn[k] = (b + 1) * 48 / SR;
            }
            for (int k = 0; k < 61; ++k) endLevel = std::max (endLevel, e.firingLevel (k));
            return endLevel;
        };
        std::vector<double> t;
        sweep (false, { 0, 4, 7 }, 10.0, t);
        std::vector<int> keys; for (int k = 0; k < 61; ++k) if (t[k] >= 0.0) keys.push_back (k);
        CHECK ((keys == std::vector<int> { 19, 24, 28, 31, 36, 40, 43, 48, 52 }),
               "Golden Harp: sweeps the chord tones (C E G) from F2 to E5 (Lowrey), no others");
        bool rising = true; for (size_t i = 1; i < keys.size(); ++i) rising = rising && t[keys[i]] > t[keys[i - 1]];
        CHECK (rising, "Golden Harp: the notes come in order, upwards");
        const double slowSpan = t[52] - t[19];
        std::vector<double> tf; sweep (true, { 0, 4, 7 }, 10.0, tf);
        const double fastSpan = tf[52] - tf[19];
        std::printf ("info: Golden Harp sweep G2..E5: Slow %.3f s, Fast %.3f s\n", slowSpan, fastSpan);
        CHECK (slowSpan > 0.8 && fastSpan < 0.5 && fastSpan > 0.2, "Golden Harp: Slow and Fast sweep times");
        std::vector<double> tr; sweep (false, { 0, 4, 7 }, 0.3, tr);
        CHECK (tr[19] >= 0.0 && tr[52] < 0.0, "Golden Harp: letting the footswitch go stops the sweep");
        std::vector<double> tn; sweep (false, {}, 10.0, tn);
        bool none = true; for (double v : tn) none = none && v < 0.0;
        CHECK (none, "Golden Harp: no chord held, no notes");
    }

    // ------------------------------------------------ the Symphonizer synthesizer (2026-12-22, in the Brass Symphonizer's place)
    {
        auto rms = [] (const std::vector<float>& x, size_t from) { double a = 0; for (size_t i = from; i < x.size(); ++i) a += (double) x[i] * x[i]; return std::sqrt (a / (double) (x.size() - from)); };
        auto play = [&] (const SynthSymphonizer::Params& sp, bool cancel, int swellVoice, double holdSec, double tailSec, std::vector<float>* hold = nullptr,
                         double* tailRms = nullptr, bool* stillActive = nullptr, std::vector<int> keys = { 24 })
        {
            Engine e; e.prepare (SR); Settings s; s.synth = sp; s.synthCancel = cancel;
            if (swellVoice >= 0) s.voice[swellVoice] = 1.0f;
            e.setSettings (s);
            for (int k : keys) e.noteOn (Engine::kUpper, k);
            std::vector<float> x ((size_t) (SR * holdSec)); e.render (x.data(), (int) x.size());
            for (int k : keys) e.noteOff (Engine::kUpper, k);
            std::vector<float> t ((size_t) (SR * tailSec)); e.render (t.data(), (int) t.size());
            if (tailRms != nullptr) *tailRms = rms (t, t.size() - (size_t) (SR * 0.1));
            if (stillActive != nullptr) *stillActive = e.brassActive();
            if (hold != nullptr) *hold = x;
            bool ok = true; for (float v : x) ok = ok && std::isfinite (v); for (float v : t) ok = ok && std::isfinite (v);
            return ok ? rms (x, (size_t) (SR * 0.2)) : -1.0;
        };
        SynthSymphonizer::Params off, on; on.volume = 0.7f;
        // volume at zero: the organ bit-identical (here: silent, nothing else drawn)
        {
            std::vector<float> a, b;
            play (off, false, 5, 0.5, 0.1, &a);
            Settings s0; s0.voice[5] = 1.0f;
            Engine e; e.prepare (SR); e.setSettings (s0); e.noteOn (Engine::kUpper, 24);
            b.assign (a.size(), 0.0f); e.render (b.data(), (int) b.size());
            CHECK (a == b, "Synth: volume at zero, the organ bit-identical");
        }
        double tail = 1.0; bool active = true;
        const double lv = play (on, false, -1, 0.5, 1.5, nullptr, &tail, &active);
        std::printf ("info: Synth C4 RMS (8' saw, volume 0.7): %.1f dB; 1.4 s after the release %.2g\n", 20 * std::log10 (std::max (lv, 1e-12)), tail);
        CHECK (lv > 1e-3, "Synth: an upper key sounds");
        CHECK (tail < 1e-6, "Synth: a released key fades out to nothing");
        // in time with the DAW (2026-12-26): the Repeat strikes on the grid, once a beat, also when the transport's
        // position wavers by a sample and when it jumps back to the top; the Tremolo is loudest on the beat
        {
            constexpr int block = 64, period = 6000;   // 1/16 at 120 BPM
            bool held[SynthSymphonizer::kNumKeys] {}, none[SynthSymphonizer::kNumKeys] {};
            held[24] = true;
            auto run = [&] (bool repeat, bool trem, int startAt, int jumpAt)
            {
                SynthSymphonizer y; y.prepare (SR);
                auto q = on; q.wave = SynthSymphonizer::Pulse; q.aS = 1.0f; q.envAmt = 0.0f; q.cutoff = 1.0f; q.aA = 0.0f;
                if (repeat) { q.repeat = 0.5f; q.repeatPeriod = period / SR; }
                if (trem) { q.tremDepth = 1.0f; q.tremPeriod = period / SR; }
                y.set (q);
                std::vector<float> x;
                for (int n = 0; n < 24 * period; n += block)
                {
                    const int waver = (n / block) % 3 - 1;
                    const int at = startAt + n - (n >= jumpAt ? jumpAt : 0);
                    const double ph = (double) ((at + waver + period) % period) / period;
                    y.sync (repeat ? ph : -1.0, trem ? ph : -1.0);
                    for (int i = 0; i < block; ++i) { float a, b; y.process (held, none, -1, nullptr, a, b); x.push_back (a); }
                }
                return x;
            };
            auto level = [] (const std::vector<float>& x, int from, int len) { double a = 0; for (int i = from; i < from + len; ++i) a += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (a / len); };
            // the start of each dip below half the level, in windows of one cycle's length or so
            auto strikes = [&] (const std::vector<float>& x)
            {
                std::vector<int> at; bool low = true;
                for (int i = 4 * period; i + 48 < (int) x.size(); i += 24)
                {
                    double top = 0; for (int j = i; j < i + 48; ++j) top = std::max (top, (double) std::fabs (x[(size_t) j]));
                    double full = 0; for (int j = i - 3000; j < i; ++j) full = std::max (full, (double) std::fabs (x[(size_t) j]));
                    if (! low && top < 0.45 * full) { at.push_back (i); low = true; }
                    else if (top > 0.8 * full) low = false;
                }
                return at;
            };
            const int far = 1 << 30;
            const auto grid = strikes (run (true, false, 1500, far));
            int off = 0;
            for (int t : grid) { const int d = (t + 1500) % period; if (d > 480) ++off; }
            CHECK (grid.size() == 20 && off == 0, "Synth Repeat with SYNC: one strike a beat, on the beat (%d strikes of 20, %d off)", (int) grid.size(), off);
            const auto jumped = run (false, true, 0, 10 * period + 2944);   // half a beat early: from the quietest to the loudest
            double loud = 1.0e9, soft = 0.0;
            for (int b = 4; b < 9; ++b) { loud = std::min (loud, level (jumped, b * period - 200, 400)); soft = std::max (soft, level (jumped, b * period + period / 2 - 200, 400)); }
            CHECK (loud > 10.0 * soft, "Synth Tremolo with SYNC: loudest on the beat, silent half way (%.3f, %.4f)", loud, soft);
            for (int b = 11; b < 20; ++b) { const int t = b * period + 2944; loud = std::min (loud, level (jumped, t - 200, 400)); }
            CHECK (loud > 10.0 * soft, "Synth Tremolo with SYNC: back on the beat after the transport jumps (%.3f)", loud);
        }
        // every wave, filter type and both modes, with the faders at their ends: sounds and stays finite
        int bad = 0, quiet = 0;
        for (int w = 0; w < 3; ++w)
            for (int f = 0; f < 3; ++f)
                for (int m = 0; m < 2; ++m)
                    for (float edge : { 0.0f, 1.0f })
                    {
                        SynthSymphonizer::Params q = on; q.wave = w; q.ftype = f; q.solo = m == 1;
                        q.res = edge; q.cutoff = 1.0f - 0.5f * edge; q.envAmt = edge; q.kbd = edge; q.pw = edge; q.pwm = edge;
                        q.f16 = q.f4 = edge; q.tremDepth = edge; q.vibDepth = edge; q.aA = q.fA = edge;
                        const double r = play (q, false, -1, 0.6, 0.2, nullptr, nullptr, nullptr, { 0, 24, 28, 31, 60 });
                        if (r < 0.0) ++bad; else if (r < 1e-4) ++quiet;
                    }
        CHECK (bad == 0 && quiet == 0, "Synth: every wave, filter and mode at the faders' ends sounds and stays finite (%d not finite, %d quiet)", bad, quiet);
        // every wave is from the synthesizer's own generator (2027-01-02): the strip's vibrato bends all three; and a Saw is not the Square
        {
            for (int w : { (int) SynthSymphonizer::Square, (int) SynthSymphonizer::Saw, (int) SynthSymphonizer::Pulse })
            {
                SynthSymphonizer::Params q = on; q.wave = w; q.pw = 0.3f; q.cutoff = 1.0f; q.envAmt = 0.0f;
                SynthSymphonizer::Params qv = q; qv.vibDelay = 0.0f; qv.vibDepth = 1.0f;
                std::vector<float> a, b; play (q, false, -1, 0.8, 0.05, &a); play (qv, false, -1, 0.8, 0.05, &b);
                CHECK (a != b, "Synth: the %s takes the strip's vibrato", w == 0 ? "Square" : w == 1 ? "Saw" : "Pulse");
            }
            SynthSymphonizer::Params qs = on, qw = on; qs.wave = SynthSymphonizer::Square; qw.wave = SynthSymphonizer::Saw;
            std::vector<float> a, b; play (qs, false, -1, 0.4, 0.05, &a); play (qw, false, -1, 0.4, 0.05, &b);
            CHECK (a != b, "Synth: Saw differs from Square");
            // all follow the organ's glide (a semitone down), and the TUNING reaches them through the engine
            for (int w : { (int) SynthSymphonizer::Square, (int) SynthSymphonizer::Saw, (int) SynthSymphonizer::Pulse })
            {
                SynthSymphonizer::Params qp = on; qp.wave = w; qp.pw = 0.3f; qp.cutoff = 1.0f; qp.envAmt = 0.0f;
                auto glided = [&] (bool glide, float cents = 0.0f)
                {
                    qp.tuneCents = cents;
                    Engine e; e.prepare (SR); Settings s; s.synth = qp; e.setSettings (s);
                    e.setGlideSwitch (glide); e.noteOn (Engine::kUpper, 24);
                    std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size());
                    int zc = 0; for (size_t i = (size_t) (SR * 0.25); i + 1 < x.size(); ++i) zc += (x[i] <= 0.0f && x[i + 1] > 0.0f) ? 1 : 0;
                    return zc;
                };
                const int z0 = glided (false), z1 = glided (true);
                CHECK (z1 < z0 && z1 > z0 * 0.88, "Synth: wave %d follows the organ's glide down a semitone (%d -> %d crossings)", w, z0, z1);
                const int zt = glided (false, -100.0f);
                CHECK (std::abs (zt - z1) <= 2, "Synth: wave %d, TUNING a semitone down (%d -> %d crossings)", w, z0, zt);
            }
            // the 4' sounds up to the top key
            for (int w : { (int) SynthSymphonizer::Square, (int) SynthSymphonizer::Saw })
            {
                SynthSymphonizer::Params q = on; q.wave = w; q.f8 = 0.0f; q.f4 = 1.0f; q.cutoff = 1.0f;
                CHECK (play (q, false, -1, 0.5, 0.05, nullptr, nullptr, nullptr, { 60 }) > 1e-3, "Synth: the %s 4' sounds on the top key", w == 0 ? "Square" : "Saw");
            }
        }
        // Cancel Upper: the upper organ silenced, the synthesizer left
        const double trumpet = play (off, false, 8, 0.5, 0.1), synthAlone = play (on, false, -1, 0.5, 0.1), cancelled = play (on, true, 8, 0.5, 0.1);
        CHECK (trumpet > 1e-3 && std::abs (cancelled - synthAlone) < synthAlone * 0.02, "Synth: Cancel Upper leaves only the synthesizer");
        // tremolo swings the level
        {
            SynthSymphonizer::Params q = on; q.tremDepth = 1.0f;
            std::vector<float> x; play (q, false, -1, 1.0, 0.1, &x);
            double lo = 1e9, hi = 0;
            for (size_t w = (size_t) (SR * 0.3); w + 480 <= x.size(); w += 480)
            {
                double a = 0; for (size_t i = w; i < w + 480; ++i) a += (double) x[i] * x[i];
                a = std::sqrt (a / 480.0); lo = std::min (lo, a); hi = std::max (hi, a);
            }
            CHECK (hi / std::max (lo, 1e-9) > 2.0, "Synth: Tremolo Depth swings the level");
        }
        // the filter envelope (the Wow): bright at the top, dark again once it has decayed
        {
            SynthSymphonizer::Params q = on; q.cutoff = 0.25f; q.envAmt = 0.8f; q.fA = 0.3f; q.fD = 0.4f; q.fS = 0.0f;
            std::vector<float> x; play (q, false, -1, 1.5, 0.1, &x);
            auto bright = [&] (double t0)
            {
                const double c = std::exp (-2.0 * 3.14159265358979 * 1000.0 / SR);
                double hp = 0, prev = 0, eh = 0, ea = 0;
                for (size_t i = (size_t) (SR * t0); i < (size_t) (SR * (t0 + 0.05)); ++i)
                { hp = c * (hp + x[i] - prev); prev = x[i]; eh += hp * hp; ea += (double) x[i] * x[i]; }
                (void) ea;
                return std::sqrt (eh / (0.05 * SR));   // the level above 1 kHz
            };
            double top = 0; for (double t = 0.0; t < 0.6; t += 0.02) top = std::max (top, bright (t));
            const double late = bright (1.4);
            std::printf ("info: Synth filter envelope, level above 1 kHz: top %.3g, late %.3g\n", top, late);
            CHECK (top > 3.0 * late, "Synth: the filter envelope opens the filter, then it closes (the Wow)");
        }
        // Solo: only the highest key
        {
            SynthSymphonizer::Params q = on; q.solo = true;
            const double one = play (q, false, -1, 0.5, 0.1, nullptr, nullptr, nullptr, { 36 }), chord = play (q, false, -1, 0.5, 0.1, nullptr, nullptr, nullptr, { 24, 28, 36 });
            CHECK (std::abs (one - chord) < one * 0.02, "Synth Solo: a chord plays only its highest key");
        }
        // Repeat (the Orchestral's Mandolin): a percussive note held keeps being struck; without it, it dies away
        {
            SynthSymphonizer::Params q = on; q.aA = 0.0f; q.aD = 0.3f; q.aS = 0.0f;
            std::vector<float> x0, x1;
            play (q, false, -1, 2.0, 0.1, &x0);
            q.repeat = 0.5f;
            play (q, false, -1, 2.0, 0.1, &x1);
            auto late = [&] (const std::vector<float>& x) { double a = 0; for (size_t i = (size_t) (SR * 1.5); i < x.size(); ++i) a += (double) x[i] * x[i]; return std::sqrt (a / (double) (x.size() - (size_t) (SR * 1.5))); };
            std::printf ("info: Synth Repeat, level 1.5-2 s into a held percussive note: %.3g without, %.3g with\n", late (x0), late (x1));
            CHECK (late (x1) > 10.0 * late (x0) && late (x1) > 1e-3, "Synth Repeat: a held percussive note is struck again and again");
        }
        // ... and a tick of it is no click: on a dark sustained note no sample steps further than the held note's own do
        // (each tick used to drop the envelope to a fifth within one sample)
        {
            SynthSymphonizer::Params q = on; q.cutoff = 0.35f; q.envAmt = 0.0f; q.aA = 0.3f;
            std::vector<float> x0, x1;
            play (q, false, -1, 2.0, 0.1, &x0);
            q.repeat = 1.0f;
            play (q, false, -1, 2.0, 0.1, &x1);
            auto step = [&] (const std::vector<float>& x) { float m = 0; for (size_t i = (size_t) (SR * 0.5); i < (size_t) (SR * 1.9); ++i) m = std::max (m, std::abs (x[i] - x[i - 1])); return m; };
            std::printf ("info: Synth Repeat, largest step between two samples: %.3g held, %.3g repeating\n", step (x0), step (x1));
            CHECK (step (x0) > 0.0f && step (x1) < 1.5f * step (x0), "Synth Repeat: the ticks do not click");
        }
        // the mixer (owner, 2026-12-24): the GAK25H's four brass networks beside the synthesizer's own filter, one sum
        {
            auto mix = [&] (float own, float flugel, float cornet, float krumet, float post)
            {
                SynthSymphonizer::Params q = on; q.wave = SynthSymphonizer::Square; q.aA = 0.0f; q.aS = 1.0f;
                q.mixFilter = own; q.mixBrass[0] = flugel; q.mixBrass[1] = cornet; q.mixBrass[2] = krumet; q.mixBrass[3] = post;
                std::vector<float> x; play (q, false, -1, 0.5, 0.1, &x); return x;
            };
            auto differ = [&] (const std::vector<float>& a, const std::vector<float>& b, const std::vector<float>* c = nullptr)
            { std::vector<float> d (a.size()); for (size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i] - (c != nullptr ? (*c)[i] : 0.0f); return rms (d, (size_t) (SR * 0.1)); };
            auto from = (size_t) (SR * 0.1);
            const auto own = mix (1, 0, 0, 0, 0);
            const std::vector<float> net[4] = { mix (0, 1, 0, 0, 0), mix (0, 0, 1, 0, 0), mix (0, 0, 0, 1, 0), mix (0, 0, 0, 0, 1) };
            bool sound = true, apart = true;
            for (int i = 0; i < 4; ++i)
            {
                sound = sound && rms (net[i], from) > 1e-3;
                for (int j = 0; j < i; ++j) apart = apart && differ (net[i], net[j]) > 0.1 * rms (net[i], from);
            }
            CHECK (sound && apart, "Synth mixer: Flugel, Cornet, Krumet and Post each sound, each with its own tone");
            const auto tuba = mix (0, 1, 1, 0, 0), layered = mix (1, 0, 1, 0, 0);
            // the pre-amp after them bends the sum by a hair
            CHECK (differ (tuba, net[0], &net[1]) < 0.02 * rms (tuba, from), "Synth mixer: Flugel with Cornet is their sum (the GAK's Tuba)");
            CHECK (differ (layered, own, &net[1]) < 0.02 * rms (layered, from), "Synth mixer: a brass network adds to the synthesizer's own filter");
            CHECK (rms (mix (0, 0, 0, 0, 0), from) < 1e-5, "Synth mixer: every fader at the bottom, silent");   // what the attack leaves, more or less by where in its cycle the tone was
        }
        // the MX-1's beside the filter (owner, 2027-01-02)
        {
            // straight from the synthesizer, its bank's squares made here at any pitch: what comes out is its own doing
            auto run = [&] (SynthSymphonizer::Params q, std::vector<int> played, double seconds)
            {
                SynthSymphonizer y; y.prepare (SR); q.volume = 0.7f; y.set (q); y.reset();
                bool up[61] {}, low[61] {};
                for (int k : played) up[k] = true;
                std::vector<float> x ((size_t) (SR * seconds));
                double ph[65] {}; float sq[65];
                for (auto& out : x)
                {
                    for (int t = 0; t < 65; ++t) { ph[t] += 65.40639 * std::pow (2.0, t / 12.0) / SR; ph[t] -= std::floor (ph[t]); sq[t] = ph[t] < 0.5 ? 1.0f : -1.0f; }
                    float toEns; y.process (up, low, -1, sq, out, toEns);
                }
                return x;
            };
            auto at = [&] (const std::vector<float>& x, double hz, double from)
            {
                std::complex<double> z = 0; const size_t i0 = (size_t) (SR * from);
                for (size_t i = i0; i < x.size(); ++i) z += (double) x[i] * (0.5 - 0.5 * std::cos (6.283185307179586 * (double) (i - i0) / (double) (x.size() - i0))) * std::polar (1.0, -6.283185307179586 * hz * (double) i / SR);
                return 20.0 * std::log10 (std::abs (z) + 1e-12);
            };
            SynthSymphonizer::Params q; q.aA = 0.0f; q.aS = 1.0f; q.wave = SynthSymphonizer::Square; q.own = true;
            // Oboe and Banjo: a harmonic under a resonance stands out of its neighbours, by the same hertz on two notes
            auto only = q; only.mixFilter = 0.0f; only.oboe = 1.0f;
            const auto oboe = run (only, { 12 }, 1.0), flat = run ([&] { auto f = q; f.mixFilter = 0.0f; f.mixBrass[2] = 1.0f; return f; }(), { 12 }, 1.0);
            auto gain = [&] (const std::vector<float>& x, int h) { const double f = 130.8128 * h; return at (x, f, 0.3) - at (flat, f, 0.3); };
            std::printf ("info: Oboe on C3, 3rd, 9th, 15th, 27th harmonic: %.1f %.1f %.1f %.1f dB\n", gain (oboe, 3), gain (oboe, 9), gain (oboe, 15), gain (oboe, 27));
            CHECK (gain (oboe, 9) > gain (oboe, 3) + 10.0 && gain (oboe, 9) > gain (oboe, 15) + 6.0 && gain (oboe, 27) > gain (oboe, 21), "Oboe: two resonances, near 1.1 and 3.5 kHz");
            only.oboe = 0.0f; only.banjo = 1.0f;
            const auto banjo = run (only, { 12 }, 1.0);
            std::printf ("info: Banjo on C3, 1st, 5th, 11th, 35th harmonic: %.1f %.1f %.1f %.1f dB\n", gain (banjo, 1), gain (banjo, 5), gain (banjo, 11), gain (banjo, 35));
            CHECK (gain (banjo, 5) > gain (banjo, 1) + 20.0 && gain (banjo, 5) > gain (banjo, 11) + 5.0 && gain (banjo, 35) > gain (banjo, 11) + 5.0, "Banjo: two resonances, near 0.7 and 4.5 kHz");
            // Strike: at the start of the note, gone while it is held
            only.banjo = 0.0f; only.strike = 1.0f;
            const auto strike = run (only, { 24 }, 1.0);
            CHECK (rms (std::vector<float> (strike.begin(), strike.begin() + (long) (SR * 0.03)), 0) > 1e-3 && rms (strike, (size_t) (SR * 0.5)) == 0.0, "Strike: a tick at the start of the note and nothing after");
            // Breath: each note of the Pulse opens wide and closes to its width, and leaves it alone once it has
            {
                auto thin = q; thin.wave = SynthSymphonizer::Pulse; thin.pw = 0.2f; thin.cutoff = 1.0f; thin.envAmt = 0.0f;
                auto airy = thin; airy.breath = 1.0f;
                const auto x = run (thin, { 12 }, 1.2), b = run (airy, { 12 }, 1.2);
                double early = 0.0, late = 0.0, mid = 0.0;
                for (size_t i = (size_t) (SR * 0.02); i < (size_t) (SR * 0.08); ++i) early = std::max (early, (double) std::abs (b[i] - x[i]));
                // the pulse's middle line is left out with the Breath, so the two differ by a steady voltage at the end
                for (size_t i = (size_t) (SR * 1.0); i < b.size(); ++i) mid += (double) (b[i] - x[i]) / (double) (b.size() - (size_t) (SR * 1.0));
                for (size_t i = (size_t) (SR * 1.0); i < b.size(); ++i) late = std::max (late, std::abs ((double) (b[i] - x[i]) - mid));
                CHECK (early > 0.05 && late < 0.1 * early, "Breath: the pulse moves at the start of the note and then stands at its width (%.3f, %.4f)", early, late);
            }
            // Tuning: the generator here; its octaves are one count, divided
            auto tuned = q; tuned.tuneCents = 50.0f;
            const double c5 = 65.40639 * 4.0, up = c5 * std::pow (2.0, 50.0 / 1200.0);
            const auto in = run (q, { 24 }, 2.0), out = run (tuned, { 24 }, 2.0);
            CHECK (at (in, c5, 0.5) > at (in, up, 0.5) + 30.0 && at (out, up, 0.5) > at (out, c5, 0.5) + 30.0, "Tuning: half a semitone up the whole sound is half a semitone up");
            CHECK (std::abs (at (in, c5, 0.5) - at (out, up, 0.5)) < 0.5, "Tuning: as loud as in tune");
            tuned.f4 = 1.0f;
            auto later = [&] (double seconds) { const auto x = run (tuned, { 24 }, seconds); return std::vector<float> (x.end() - (long) (SR * 0.2), x.end()); };
            CHECK (std::abs (rms (later (0.6), 0) - rms (later (1.37), 0)) < 0.02 * rms (later (0.6), 0), "Tuning: the octaves stay locked, as out of dividers");
        }
        // the Wow Wow (back on 2026-12-24): a voice of the Swell with a filter that opens once per phrase
        {
            struct Heard { std::vector<float> x; double early, late; };
            auto wow = [&] (int mode, bool symph, bool legato, int upperKey = 24, bool lowerKey = false)
            {
                Engine e; e.prepare (SR); Settings s; s.wowMode = mode; s.wowAttack = 1.0f; s.wowDecay = 0.0f; s.symphOn = symph;
                e.setSettings (s);
                Heard h; h.x.resize ((size_t) (SR * 2.0));
                if (upperKey >= 0) e.noteOn (Engine::kUpper, upperKey);
                if (lowerKey) e.noteOn (Engine::kLower, 24);
                const int one = (int) (SR * 1.0);
                e.render (h.x.data(), one);
                if (upperKey >= 0 && ! legato) { e.noteOff (Engine::kUpper, upperKey); std::vector<float> gap ((size_t) (SR * 0.6)); e.render (gap.data(), (int) gap.size()); }
                if (upperKey >= 0) e.noteOn (Engine::kUpper, upperKey + 7);
                if (upperKey >= 0 && legato) e.noteOff (Engine::kUpper, upperKey);
                e.render (h.x.data() + one, one);
                // how bright it is (its share above 1 kHz) just after the second note, and once it has been held
                auto bright = [&] (double t0, double t1)
                {
                    const double c = std::exp (-2.0 * 3.14159265358979 * 1000.0 / SR);
                    double hp = 0, prev = 0, eh = 0, ea = 0;
                    for (size_t i = (size_t) (SR * t0); i < (size_t) (SR * t1); ++i)
                    { hp = c * (hp + h.x[i] - prev); prev = h.x[i]; eh += hp * hp; ea += (double) h.x[i] * h.x[i]; }
                    return std::sqrt (eh / std::max (ea, 1e-30));
                };
                h.early = bright (1.05, 1.08); h.late = bright (1.7, 1.95);
                return h;
            };
            const auto mute = wow (0, true, false), w1 = wow (1, true, false), full = wow (2, true, false), held = wow (1, true, true), hidden = wow (1, false, false);
            CHECK (rms (mute.x, 0) < 1e-6 && rms (w1.x, 0) > 1e-3 && rms (full.x, 0) > 1e-3 && w1.x != full.x, "Wow Wow: silent on Mute, On and Full sound, each its own way");
            std::printf ("info: Wow Wow, brightness just after a new note against held: %.2f after a gap, %.2f legato\n", w1.early / w1.late, held.early / held.late);
            CHECK (w1.early < 0.7 * w1.late && held.early > 0.8 * held.late, "Wow Wow: the filter opens at each phrase, not at each note of one");
            CHECK (hidden.x == w1.x, "Wow Wow: it needs no Symphonizer switch");
            CHECK (rms (wow (1, true, false, -1, true).x, 0) < 1e-6, "Wow Wow: the lower manual does not play it");
            // muted with a key held, the key let go, on again: it comes back at rest
            {
                Settings playing; playing.wowMode = 1;
                Settings muted = playing; muted.wowMode = 0;
                auto start = [&] (bool usedBefore, bool withKey)
                {
                    Engine e; e.prepare (SR);
                    std::vector<float> y ((size_t) (SR * 1.0));
                    e.setSettings (usedBefore ? playing : muted);
                    if (usedBefore) e.noteOn (Engine::kUpper, 24);
                    e.render (y.data(), (int) y.size());
                    e.setSettings (muted);
                    e.render (y.data(), (int) y.size());
                    if (usedBefore) e.noteOff (Engine::kUpper, 24);
                    e.render (y.data(), (int) y.size());
                    e.setSettings (playing);
                    if (withKey) e.noteOn (Engine::kUpper, 31);
                    e.render (y.data(), (int) y.size());
                    return y;
                };
                CHECK (rms (start (true, false), 0) < 1e-6, "Wow Wow: a key held at the Mute does not sound when it comes back");
                const auto again = start (true, true), first = start (false, true);
                double diff = 0;
                for (size_t i = 0; i < again.size(); ++i) diff = std::max (diff, (double) std::fabs (again[i] - first[i]));
                CHECK (diff < 1e-5, "Wow Wow: back from the Mute, the first phrase opens from closed (max difference %.1e)", diff);
            }
        }
        // Pedals (the D575's Double Bass): the lowest pedal key plays it, the manuals do not; Cancel on the lower manual
        {
            auto pedalRun = [&] (int manual, bool pedalKey, bool upperKey)
            {
                Engine e; e.prepare (SR); Settings s; s.synth = on; s.synth.manual = manual;
                e.setSettings (s);
                if (pedalKey) e.noteOn (Engine::kPedal, 3);
                if (upperKey) e.noteOn (Engine::kUpper, 24);
                std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size());
                bool ok = true; for (float v : x) ok = ok && std::isfinite (v);
                return ok ? rms (x, (size_t) (SR * 0.2)) : -1.0;
            };
            CHECK (pedalRun (2, true, false) > 1e-3 && pedalRun (2, false, true) < 1e-6, "Synth on the pedals: a pedal key plays it, an upper key does not");
            CHECK (pedalRun (1, true, false) < 1e-6, "Synth on the upper manual: a pedal key does not play it");
            Engine e; e.prepare (SR); Settings s; s.synth = on; s.synth.manual = 0; s.synthCancel = true; s.voice[kVoiceGreatBase + 1] = 1.0f;
            e.setSettings (s);
            Engine e2; e2.prepare (SR); Settings s2 = s; s2.synthCancel = false; s2.synth.volume = 0.0f; e2.setSettings (s2);
            for (auto* en : { &e, &e2 }) en->noteOn (Engine::kLower, 24);
            std::vector<float> x ((size_t) (SR * 0.5)), y ((size_t) (SR * 0.5));
            e.render (x.data(), (int) x.size()); e2.render (y.data(), (int) y.size());
            SynthSymphonizer::Params lowerOnly = on; lowerOnly.manual = 0;
            Engine e3; e3.prepare (SR); Settings s3; s3.synth = lowerOnly; e3.setSettings (s3); e3.noteOn (Engine::kLower, 24);
            std::vector<float> z ((size_t) (SR * 0.5)); e3.render (z.data(), (int) z.size());
            CHECK (rms (y, (size_t) (SR * 0.2)) > 1e-3 && std::abs (rms (x, (size_t) (SR * 0.2)) - rms (z, (size_t) (SR * 0.2))) < rms (z, (size_t) (SR * 0.2)) * 0.02,
                   "Synth on the lower manual with Cancel: the Great's own voices silenced, only the synthesizer");
        }
    }

    // ------------------------------------------------ the MX-1's Symphonizers (2027-01-02): four-pole filter, Solo, Double Bass
    {
        auto run = [] (const Settings& s, std::vector<std::pair<int, int>> keys, double seconds = 1.0)
        {
            auto e = std::make_unique<Engine>(); e->prepare (SR); e->setSettings (s);
            for (auto [division, key] : keys) e->noteOn (division, key);
            // as the plugin runs it, the Ensemble's speakers beside the amplifier: here all of them added up
            tube::TubeAmp t; t.prepare (SR);
            constexpr int blk = 480;
            float l[blk], r[blk], ens[4][blk]; for (auto& b : ens) std::fill (b, b + blk, 0.0f);
            e->setEnsembleOutputs (ens[0], ens[1]);
            std::vector<float> x; x.reserve ((size_t) (SR * seconds));
            for (int pos = 0; pos < (int) (SR * (0.5 + seconds)); pos += blk)
            {
                for (auto& b : ens) std::fill (b, b + blk, 0.0f);
                e->render (l, blk, t, nullptr, nullptr, r);
                const bool wrote = e->ensembleWrote();
                if (pos >= (int) (SR * 0.5)) for (int i = 0; i < blk; ++i) x.push_back (l[i] + r[i] + (wrote ? ens[0][i] + ens[1][i] : 0.0f));
            }
            return x;
        };
        auto rms = [] (const std::vector<float>& x) { double a = 0; for (float v : x) a += (double) v * v; return std::sqrt (a / (double) x.size()); };
        auto tone = [] (const std::vector<float>& x, double f)
        {
            double re = 0, im = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) x.size()), p = 2.0 * 3.14159265358979323846 * f * (double) i / SR;
                re += w * x[i] * std::cos (p); im += w * x[i] * std::sin (p);
            }
            return 4.0 * std::hypot (re, im) / (double) x.size();
        };
        auto dB = [] (double a, double b) { return 20.0 * std::log10 (std::max (a, 1e-12) / std::max (b, 1e-12)); };
        // the slope, on the synthesizer itself: an open tone against the same one through the filter, far above the corner
        auto filtered = [&] (bool fourPole, float cutoff, float res)
        {
            SynthSymphonizer y; y.prepare (SR);
            SynthSymphonizer::Params p; p.volume = 0.5f; p.wave = SynthSymphonizer::Saw; p.own = true; p.cutoff = cutoff; p.res = res; p.envAmt = 0.0f; p.kbd = 0.0f;
            p.aA = 0.0f; p.aS = 1.0f; p.fourPole = fourPole;
            y.set (p);
            bool held[SynthSymphonizer::kNumKeys] {}, none[SynthSymphonizer::kNumKeys] {}; held[12] = true;
            float sq[256] {};
            std::vector<float> x; x.reserve ((size_t) SR);
            for (int i = 0; i < (int) (SR * 1.5); ++i) { float m = 0, n = 0; y.process (held, none, -1, sq, m, n); if (i >= (int) (SR * 0.5)) x.push_back (m + n); }
            return x;
        };
        const double f0 = measureFreq (filtered (true, 0.2f, 0.0f));
        const auto low2 = filtered (false, 0.3f, 0.0f), low4 = filtered (true, 0.3f, 0.0f), open = filtered (true, 1.0f, 0.0f);
        auto slope = [&] (const std::vector<float>& x) { return dB (tone (x, 32.0 * f0) / tone (open, 32.0 * f0), tone (x, 16.0 * f0) / tone (open, 16.0 * f0)); };
        std::printf ("info: Synth Low Pass on %.1f Hz, an octave higher: 12 dB key %.1f dB, 24 dB key %.1f dB\n", f0, slope (low2), slope (low4));
        CHECK (std::abs (slope (low4) + 24.0) < 3.0 && std::abs (slope (low2) + 12.0) < 3.0, "Synth: the two Low Passes fall 12 and 24 dB an octave");
        bool tame = true;
        for (float cutoff : { 0.0f, 0.3f, 0.6f, 0.9f, 1.0f }) { const auto x = filtered (true, cutoff, 1.0f); for (float v : x) tame = tame && std::isfinite (v) && std::abs (v) < 4.0f; }
        CHECK (tame, "Synth: the four-pole filter stays in bounds with its resonance up, over the whole range");

        Settings none; Settings solo; solo.solo.volume = 0.7f; solo.solo.manual = 1; solo.solo.solo = solo.solo.own = solo.solo.fourPole = true; solo.solo.cutoff = 0.8f;
        const auto chord = run (solo, { { Engine::kUpper, 12 }, { Engine::kUpper, 16 }, { Engine::kUpper, 19 } });
        const auto top = run (solo, { { Engine::kUpper, 19 } });
        CHECK (rms (chord) > 1e-3 && std::abs (dB (rms (chord), rms (top))) < 0.3, "Solo: of a chord only the highest note sounds");
        CHECK (rms (run (solo, { { Engine::kLower, 12 } })) < 1e-6, "Solo: on the Swell, the Great's keys do not play it");
        Settings both = solo; both.synth.volume = 0.7f; both.synth.manual = 1;
        Settings orch = both; orch.solo.volume = 0.0f;
        const auto together = run (both, { { Engine::kUpper, 12 }, { Engine::kUpper, 16 }, { Engine::kUpper, 19 } }), alone = run (orch, { { Engine::kUpper, 12 }, { Engine::kUpper, 16 }, { Engine::kUpper, 19 } });
        CHECK (rms (together) > 1.05 * rms (alone), "Solo: it plays over the Orchestral, not instead of it");
        Settings sharp = solo; sharp.solo.tuneCents = 50.0f;
        const double ratio = measureFreq (run (sharp, { { Engine::kUpper, 24 } })) / measureFreq (run (solo, { { Engine::kUpper, 24 } }));
        CHECK (std::abs (1200.0 * std::log2 (ratio) - 50.0) < 3.0, "Solo: tuned apart from the organ, %.1f cents for 50", 1200.0 * std::log2 (ratio));

        Settings bass; bass.stringsBass = true; bass.stringsPedalVolume = 0.7f;
        CHECK (rms (run (bass, { { Engine::kPedal, 3 } })) > 1e-3, "Double Bass: a pedal plays it");
        CHECK (rms (run (bass, { { Engine::kUpper, 3 }, { Engine::kLower, 3 } })) < 1e-6, "Double Bass: the manuals do not");
        Settings quiet = bass; quiet.symphOn = false;
        CHECK (rms (run (quiet, { { Engine::kPedal, 3 } })) < 1e-6, "Double Bass and Solo: silent with the Symphonizers off");

        // the strings' volume of each manual, on the Freeman (one keyboard at a time) and the Symphonic ones (both)
        bool apart = true;
        for (int model : { 0, 1 })
            for (int manual : { 0, 1 })
            {
                Settings st; st.stringsModel = model; st.stringVoices = 1u; st.h25Strings = 31u; st.stringManual = manual; st.stringVolume = st.stringVolumeLower = 0.7f;
                const std::vector<std::pair<int, int>> key { { manual == 1 ? Engine::kUpper : Engine::kLower, 24 } };
                const double full = rms (run (st, key));
                Settings off = st; (manual == 1 ? off.stringVolume : off.stringVolumeLower) = 0.0f;
                Settings other = st; (manual == 1 ? other.stringVolumeLower : other.stringVolume) = 0.0f;
                apart = apart && full > 1e-4 && rms (run (off, key)) < 1e-5 && std::abs (dB (rms (run (other, key)), full)) < 0.2;
            }
        CHECK (apart, "Strings: each manual's volume sets its own strings and not the other's");
    }

    // ------------------------------------------------ String Symphonizer (Freeman CSS, 2026-12-19)
    {
        auto rms = [] (const std::vector<float>& x, size_t from) { double a = 0; for (size_t i = from; i < x.size(); ++i) a += (double) x[i] * x[i]; return std::sqrt (a / (double) (x.size() - from)); };
        // one keyboard (the Freeman): voices bit 0 LOW 8', bit 1 HIGH 4'; manual 0 lower, 1 upper
        auto play = [&] (unsigned voices, int manual, bool chorus, bool cancel, int greatVoice, int division, double* tailRms = nullptr,
                         bool* stillActive = nullptr, int key = 24, float reverb = 0.0f)
        {
            Engine e; e.prepare (SR); Settings s; s.stringVoices = voices; s.stringManual = manual; s.stringChorus = chorus;
            s.stringCancelLower = cancel; s.stringSustain = 0.0f; s.stringReverb = reverb;
            if (greatVoice >= 0) s.voice[greatVoice] = 1.0f;
            e.setSettings (s);
            e.noteOn (division, key);
            std::vector<float> x ((size_t) (SR * 0.6)); e.render (x.data(), (int) x.size());
            e.noteOff (division, key);
            std::vector<float> t ((size_t) (SR * (reverb > 0.0f ? 6.0 : 1.0))); e.render (t.data(), (int) t.size());
            if (tailRms != nullptr) *tailRms = rms (t, t.size() - (size_t) (SR * 0.1));
            if (stillActive != nullptr) *stillActive = e.stringsActive();
            return rms (x, (size_t) (SR * 0.3));
        };
        {
            auto with = [&] (int organ) { Engine e; Settings s; s.stringVoices = 3u; s.stringManual = 1; s.generator = organ; e.setSettings (s); e.prepare (SR); e.noteOn (Engine::kUpper, 24); std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size()); return rms (x, x.size() / 2); };
            const double a = with (GenLincolnwood), b = with (GenH25R), c = with (GenMX1);
            CHECK (a > 1e-3 && std::abs (b - a) < 0.02 * a && std::abs (c - a) < 0.02 * a, "Strings: the Freeman's sound the same on the three organs, from the Symphonizers' generator");
        }
        CHECK (play (0, 1, true, false, -1, Engine::kUpper) == 0.0, "Strings: no string lit, no sound from the string keyers");
        double tail = 1.0; bool active = true;
        const double lowL = play (1u, 0, false, false, -1, Engine::kLower, &tail, &active);
        const double highL = play (2u, 0, false, false, -1, Engine::kLower);
        const double lowU = play (1u, 1, false, false, -1, Engine::kUpper);
        const double ens = play (1u, 1, true, false, -1, Engine::kUpper);
        std::printf ("info: Strings C4 RMS: Low lower %.1f dB, High lower %.1f, Low upper %.1f, with Ensemble %.1f\n",
                     20 * std::log10 (lowL), 20 * std::log10 (highL), 20 * std::log10 (lowU), 20 * std::log10 (ens));
        CHECK (lowL > 1e-3 && highL > 1e-3 && lowU > 1e-3 && ens > 1e-3, "Strings: Low and High sound on the chosen keyboard");
        CHECK (play (3u, 1, false, false, -1, Engine::kLower) == 0.0, "Strings: set to the upper manual, the lower keys play none");
        CHECK (play (3u, 0, false, false, -1, Engine::kUpper) == 0.0, "Strings: set to the lower manual, the upper keys play none");
        CHECK (play (2u, 1, false, false, -1, Engine::kUpper, nullptr, nullptr, 52) == 0.0 && play (1u, 1, false, false, -1, Engine::kUpper, nullptr, nullptr, 52) > 1e-3,
               "Strings: High stops at C5 (Diode Keying Chart), Low plays up to C6");
        CHECK (tail < 1e-6 && active, "Strings: a released key fades out to nothing (the string stays lit)");
        double wetTail = 0.0;
        play (1u, 1, false, false, -1, Engine::kUpper, &wetTail, nullptr, 24, 1.0f);
        double midTail = 0.0;
        {
            Engine e; e.prepare (SR); Settings s; s.stringVoices = 1u; s.stringManual = 1; s.stringChorus = false; s.stringSustain = 0.0f; s.stringReverb = 1.0f;
            e.setSettings (s); e.noteOn (Engine::kUpper, 24);
            std::vector<float> x ((size_t) (SR * 0.6)); e.render (x.data(), (int) x.size());
            e.noteOff (Engine::kUpper, 24);
            std::vector<float> t ((size_t) (SR * 0.6)); e.render (t.data(), (int) t.size());
            midTail = rms (t, t.size() - (size_t) (SR * 0.1));
        }
        std::printf ("info: Strings Reverberation: 0.5 s after the key %.1f dB, 6 s after %.1f dB\n", 20 * std::log10 (midTail + 1e-12), 20 * std::log10 (wetTail + 1e-12));
        CHECK (midTail > 1e-4 && wetTail < 1e-5, "Strings: the Reverberation rings on after the key and dies away");
        const double greatAlone = play (0, 0, false, false, kVoiceGreatBase + 1, Engine::kLower);
        const double cancelled = play (1u, 0, false, true, kVoiceGreatBase + 1, Engine::kLower);
        CHECK (greatAlone > 1e-3 && std::abs (cancelled - lowL) < lowL * 0.02, "Strings: Cancel leaves only the strings on their manual");
        CHECK (play (0, 0, false, true, kVoiceGreatBase + 1, Engine::kLower) == greatAlone, "Strings: Cancel does nothing without a string lit");
        CHECK (play (1u, 1, false, true, kVoiceGreatBase + 1, Engine::kLower) == greatAlone, "Strings: Cancel leaves the other manual alone");

        // Animation: the pitch spread of the upper Viola's C4 (zero crossings of a low-passed copy;
        // Chorus off, one channel, so there is no beating to fool the count)
        auto spreadFrom = [&] (size_t before, float animation, bool touch, double from, double len)
        {
            Engine e; e.prepare (SR); Settings s; s.stringVoices = 1u; s.stringManual = 1; s.stringChorus = false; s.stringAnimation = animation;
            s.stringTouchVibrato = touch;
            e.setSettings (s);
            std::vector<float> wait (before); e.render (wait.data(), (int) wait.size());
            e.noteOn (Engine::kUpper, 24);
            std::vector<float> x ((size_t) (SR * (from + len))); e.render (x.data(), (int) x.size());
            const double c = 1.0 - std::exp (-2.0 * 3.141592653589793 * 400.0 / SR);
            double y1 = 0, y2 = 0, prev = 0, prevT = -1, mn = 1e9, mx = 0;
            // the low pass runs in first: from rest its own start moves the first crossing
            for (size_t i = (size_t) (SR * (from - 0.02)); i < x.size(); ++i)
            {
                y1 += c * (x[i] - y1); y2 += c * (y1 - y2);
                if (prev < 0 && y2 >= 0)
                {
                    const double t = (double) i - 1.0 + (-prev) / (y2 - prev);
                    if (prevT > SR * from) { mn = std::min (mn, t - prevT); mx = std::max (mx, t - prevT); }
                    prevT = t;
                }
                prev = y2;
            }
            return 1200.0 * std::log2 (mx / mn);
        };
        // Soon after the key the attack still pushes the crossings about, by up to 100 cents, depending on where in its cycle the tone
        // was: the least of several moments to press it is what the pitch does.
        auto spread = [&] (float animation, bool touch = false, double from = 1.0, double len = 3.0)
        {
            double least = 1e9;
            for (size_t before : { 1, 47, 93, 139 }) { least = std::min (least, spreadFrom (before, animation, touch, from, len)); if (from >= 1.0) break; }
            return least;
        };
        const double still = spread (0.0f), moving = spread (1.0f);
        std::printf ("info: Strings pitch spread, Animation min %.1f cents, max %.1f cents\n", still, moving);
        CHECK (still < 10.0 && moving > 30.0 && moving < 120.0, "Strings: the Animation lever sets how far the pitch moves");
        const double touchEarly = spread (1.0f, true, 0.12, 0.16), touchLate = spread (1.0f, true, 1.0, 3.0), touchFloor = spread (0.0f, true, 1.0, 3.0);
        std::printf ("info: no Touch, no Animation, same window: %.1f cents; no Touch, full Animation: %.1f cents\n", spread (0.0f, false, 0.12, 0.16), spread (1.0f, false, 0.12, 0.16));
        std::printf ("info: Touch Vibrato: 0.12-0.28 s after the key %.1f cents, after 1 s %.1f cents, Animation min %.1f cents\n", touchEarly, touchLate, touchFloor);
        CHECK (touchEarly < 10.0 && touchLate > 30.0 && touchFloor > 10.0, "Strings: Touch Vibrato holds the vibrato off after the key, and it is heard at Animation min");
    }

    // ------------------------------------------------ Brass combinations and Multi-Channel Chorus (GAK25H, 2026-12-19)
    {
        auto level = [] (unsigned brass, bool chorus, double& swingDb)
        {
            Engine e; e.prepare (SR); Settings s; s.synth.volume = brass ? 0.7f : 0.0f; s.chorusOn = chorus;
            if (brass == 0) s.voice[5] = 1.0f;   // Flute 8'
            e.setSettings (s);
            for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            std::vector<float> x ((size_t) (SR * 4)); e.render (x.data(), (int) x.size());
            double lo = 1e9, hi = 0, all = 0;
            for (size_t w = (size_t) SR; w + 2400 <= x.size(); w += 2400)
            {
                double a = 0; for (size_t i = w; i < w + 2400; ++i) a += (double) x[i] * x[i];
                all += a; a = std::sqrt (a / 2400.0); lo = std::min (lo, a); hi = std::max (hi, a);
            }
            swingDb = 20 * std::log10 (hi / std::max (lo, 1e-12));
            return std::sqrt (all / (double) (x.size() - (size_t) SR));
        };
        double sw = 0, swc = 0;
        CHECK (level (1u, false, sw) > 1e-3, "Synth: a chord sounds");
        level (0u, false, sw); level (0u, true, swc);
        std::printf ("info: Chorus on a held Flute 8' chord: level swing %.1f dB (off %.1f dB)\n", swc, sw);
        CHECK (swc > sw + 2.0 && swc < 15.0, "Multi-Channel Chorus: the lamps move the phasers");
    }

    // ------------------------------------------------ Ensemble: the H25-4 bucket-brigade chorus (2026-12-22)
    {
        // whole organ and Line; mode 0 off, 1 Ensemble, 2 Celeste; voice 5 Flute 8', 8 Trumpet 8'
        auto run = [] (bool lineMode, int mode, int voice, bool withOutputs, std::vector<float>& M, std::vector<float>& EL, std::vector<float>& ER, int& wrote, int manual = 1, int families = 3)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.prepare (SR);
            Settings s; s.voice[voice] = 1.0f; s.ensembleMode = mode; s.ensembleManual = manual;
            s.ensTibia = (families & 1) != 0; s.ensReed = (families & 2) != 0; e.setSettings (s);
            const int blk = 256, n = (int) (SR * 3) / blk * blk;
            std::vector<float> m (blk), mr (blk), g (blk), gr (blk), el (blk), er (blk);
            if (withOutputs) e.setEnsembleOutputs (el.data(), er.data());
            for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            M.assign ((size_t) n, 0.0f); EL.assign ((size_t) n, 0.0f); ER.assign ((size_t) n, 0.0f); wrote = 0;
            for (int pos = 0; pos < n; pos += blk)
            {
                std::fill (el.begin(), el.end(), 0.0f); std::fill (er.begin(), er.end(), 0.0f);
                if (lineMode) e.render (m.data(), blk, t, g.data(), nullptr, mr.data(), gr.data());
                else          e.render (m.data(), blk, t, nullptr, nullptr, mr.data());
                wrote += e.ensembleWrote() ? 1 : 0;
                for (int i = 0; i < blk; ++i) { M[(size_t) (pos + i)] = m[(size_t) i]; EL[(size_t) (pos + i)] = el[(size_t) i]; ER[(size_t) (pos + i)] = er[(size_t) i]; }
            }
        };
        auto rmsFrom = [] (const std::vector<float>& x, size_t from) { double a = 0; for (size_t i = from; i < x.size(); ++i) a += (double) x[i] * x[i]; return std::sqrt (a / (double) (x.size() - from)); };
        for (int lineMode = 0; lineMode < 2; ++lineMode)
        {
            std::vector<float> m0, m1, m2, el, er, u1, u2; int w0 = 0, w1 = 0, w2 = 0;
            run (lineMode, 0, 5, false, m0, u1, u2, w0);
            run (lineMode, 0, 5, true, m1, el, er, w1);
            bool same = true; for (size_t i = 0; i < m0.size(); ++i) same = same && m0[i] == m1[i];
            CHECK (same && w1 == 0, "Ensemble off (%s): the organ bit-identical, its speakers never written", lineMode ? "Line" : "whole organ");
            run (lineMode, 1, 5, true, m2, el, er, w2);
            same = true; for (size_t i = 0; i < m0.size(); ++i) same = same && m0[i] == m2[i];
            const double dry = rmsFrom (m2, (size_t) SR), wl = rmsFrom (el, (size_t) SR), wr = rmsFrom (er, (size_t) SR);
            double diff = 0; for (size_t i = (size_t) SR; i < el.size(); ++i) diff += std::fabs (el[i] - er[i]);
            std::printf ("info: Ensemble on a Flute 8' chord (%s): speakers %.1f / %.1f dB against the organ\n", lineMode ? "Line" : "whole organ",
                         20 * std::log10 (wl / dry), 20 * std::log10 (wr / dry));
            CHECK (same && w2 > 0 && wl > dry * 0.3 && wl < dry * 1.2 && wr > dry * 0.3 && wr < dry * 1.2 && diff > 0.0,
                   "Ensemble on the flutes: the organ itself untouched, the two speakers sound and differ (left / right)");
            run (lineMode, 1, 8, true, m2, el, er, w2);
            CHECK (rmsFrom (el, (size_t) SR) > 0.0 && rmsFrom (er, (size_t) SR) > 0.0, "Ensemble: a reed (Trumpet 8') goes through it too (owner: every tab, 2026-12-22)");
            // the manual selector (owner, 2026-12-22): the upper chord through Swell or Both, not through Great
            {
                std::vector<float> ma, eb, ea, es, eg, x1; int wa = 0;
                run (lineMode, 1, 5, true, ma, eb, x1, wa, 1);
                run (lineMode, 1, 5, true, ma, es, x1, wa, 0);
                run (lineMode, 1, 5, true, ma, eg, x1, wa, 2);
                bool sameSw = true; for (size_t i = 0; i < eb.size(); ++i) sameSw = sameSw && eb[i] == es[i];
                CHECK (sameSw && rmsFrom (eg, (size_t) SR) < 1e-6, "Ensemble Manual (%s): an upper chord goes through on Swell and Both alike, not on Great", lineMode ? "Line" : "whole organ");
            }
            // by family (owner, 2026-12-22): the flutes only with Tibia on, the Trumpet only with Reed/String/Diapason on
            {
                std::vector<float> ma, fb, fr, ft, tb, tt, x1; int wa = 0;
                run (lineMode, 1, 5, true, ma, fb, x1, wa, 1, 3);
                run (lineMode, 1, 5, true, ma, fr, x1, wa, 1, 1);
                run (lineMode, 1, 5, true, ma, ft, x1, wa, 1, 2);
                run (lineMode, 1, 8, true, ma, tb, x1, wa, 1, 3);
                run (lineMode, 1, 8, true, ma, tt, x1, wa, 1, 1);
                const double f0 = rmsFrom (fb, (size_t) SR), f1 = rmsFrom (fr, (size_t) SR), f2 = rmsFrom (ft, (size_t) SR);
                const double t0 = rmsFrom (tb, (size_t) SR), t1 = rmsFrom (tt, (size_t) SR);
                CHECK (f1 > f0 * 0.99 && f1 < f0 * 1.01 && f2 < f0 * 1e-3 && t0 > 0.0 && t1 < t0 * 1e-3,
                       "Ensemble by family (%s): the Flute through Tibia (%.3g/%.3g, off %.3g), the Trumpet through Reed/String/Diapason (%.3g, off %.3g)",
                       lineMode ? "Line" : "whole organ", f1, f0, f2, t0, t1);
            }
        }
        // the delays: 4 .. 9 ms; Celeste keeps the slow swing and drops the fast one
        auto swing = [] (int mode, double& lo, double& hi, double& wobble)
        {
            EnsembleBBD ens; ens.setMode (mode); ens.prepare (SR);
            const float none = 0.0f; float o[1][3]; std::vector<double> d;
            for (int i = 0; i < (int) (SR * 4); ++i) { ens.process (&none, o); if (i % 240 == 0) d.push_back (ens.delayMs()); }
            lo = 1e9; hi = 0; wobble = 0;
            for (size_t i = 1; i + 1 < d.size(); ++i) { lo = std::min (lo, d[i]); hi = std::max (hi, d[i]); wobble += std::fabs (d[i - 1] - 2 * d[i] + d[i + 1]); }
            wobble /= (double) d.size();
        };
        double lo1, hi1, wb1, lo2, hi2, wb2;
        swing (1, lo1, hi1, wb1); swing (2, lo2, hi2, wb2);
        std::printf ("info: Ensemble delay %.2f .. %.2f ms, Celeste %.2f .. %.2f ms; 6.3 Hz wobble %.4f vs %.4f\n", lo1, hi1, lo2, hi2, wb1, wb2);
        CHECK (lo1 > 3.5 && hi1 < 10.0 && hi1 - lo1 > 2.0 && lo2 > 3.5 && hi2 < 10.0 && hi2 - lo2 > 2.0, "Ensemble: each bucket brigade swings between about 4 and 8 ms (566 VCO around 45 kHz, 512 stages)");
        CHECK (wb1 > 3.0 * wb2, "Ensemble: Celeste stops Clock 1, the 6.3 Hz part of the swing goes");
        // the MX-1's circuit (owner, 2027-01-02): its printed clocks of 220 .. 385 kHz through 1024 stages' worth
        {
            auto swingMX1 = [] (int mode, double& lo, double& hi)
            {
                EnsembleBBD ens; ens.setCircuit (1); ens.setMode (mode); ens.prepare (SR);
                const float none = 0.0f; float o[1][3]; lo = 1e9; hi = 0;
                for (int i = 0; i < (int) (SR * 3); ++i) { ens.process (&none, o); lo = std::min (lo, ens.delayMs()); hi = std::max (hi, ens.delayMs()); }
            };
            double lo3, hi3, lo4, hi4;
            swingMX1 (1, lo3, hi3); swingMX1 (2, lo4, hi4);
            std::printf ("info: Ensemble with the MX-1's circuit: %.2f .. %.2f ms, Celeste %.2f .. %.2f ms\n", lo3, hi3, lo4, hi4);
            CHECK (std::fabs (lo3 - 1024.0 / 385.0) < 0.1 && std::fabs (hi3 - 1024.0 / 220.0) < 0.2 && hi4 - lo4 > 1.0 && hi4 - lo4 < hi3 - lo3,
                   "Ensemble, MX-1: the delay swings as its printed clocks say, less with the Celeste");
            // a held Flute: the organ itself untouched, its sides further apart than the H25-4's, about as loud; the change while it sounds has no click
            auto play = [] (int from, int to, std::vector<float>& l, std::vector<float>& r, std::vector<float>& dry)
            {
                Engine e; e.prepare (SR);
                Settings s; s.voice[5] = 1.0f; s.ensembleMode = 1; s.ensembleCircuit = from;
                const int block = 480, blocks = (int) (SR * 3) / block;
                std::vector<float> a (block), b (block), o (block);
                // (the copies add to the organ or take from it, differently on every note: notes all over the keyboard)
                for (int k : { 8, 13, 17, 22, 27, 31, 36, 41 }) e.noteOn (Engine::kUpper, k);
                for (int i = 0; i < blocks; ++i)
                {
                    if (i == blocks / 2) s.ensembleCircuit = to;
                    e.setSettings (s); e.setEnsembleOutputs (a.data(), b.data()); e.render (o.data(), block);
                    l.insert (l.end(), a.begin(), a.end()); r.insert (r.end(), b.begin(), b.end()); dry.insert (dry.end(), o.begin(), o.end());
                }
            };
            std::vector<float> l[3], r[3], dry[3];
            play (0, 0, l[0], r[0], dry[0]); play (1, 1, l[1], r[1], dry[1]); play (0, 1, l[2], r[2], dry[2]);
            auto alike = [] (const std::vector<float>& a, const std::vector<float>& b)
            {
                double ab = 0, aa = 0, bb = 0;
                for (size_t i = (size_t) SR; i < a.size(); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
                return ab / std::sqrt (aa * bb + 1e-30);
            };
            auto steepest = [] (const std::vector<float>& a) { float m = 0; for (size_t i = (size_t) SR; i + 1 < a.size(); ++i) m = std::max (m, std::fabs (a[i + 1] - a[i])); return m; };
            // heard as in the DAW, the organ with its copies
            auto heard = [] (std::vector<float> a, const std::vector<float>& d) { for (size_t i = 0; i < a.size(); ++i) a[i] += d[i]; return a; };
            for (int i = 0; i < 3; ++i) { l[i] = heard (l[i], dry[i]); r[i] = heard (r[i], dry[i]); }
            const double louder = 20.0 * std::log10 (rmsFrom (l[1], (size_t) SR) / rmsFrom (l[0], (size_t) SR));
            std::printf ("info: Flute with the Ensemble: left like right %.2f, with the MX-1's circuit %.2f, %.1f dB; steepest %.4f / %.4f, changing %.4f\n",
                         alike (l[0], r[0]), alike (l[1], r[1]), louder, steepest (l[0]), steepest (l[1]), steepest (l[2]));
            CHECK (dry[0] == dry[1] && dry[0] == dry[2], "Ensemble, MX-1: the organ itself bit-identical");
            CHECK (alike (l[1], r[1]) < alike (l[0], r[0]) - 0.05 && std::fabs (louder) < 3.0, "Ensemble, MX-1: the flutes wider, about as loud");
            CHECK (steepest (l[2]) < 1.1f * std::max (steepest (l[0]), steepest (l[1])), "Ensemble: no click when its circuit changes while it sounds");
        }
    }

    // ------------------------------------------------ the H25-4 Symphonizers (2026-12-22): the model selector
    {
        // renders a C4 chord on the upper manual; M the organ, S the two speaker channels (summed)
        auto run = [] (const Settings& s, std::vector<float>& M, std::vector<float>& S, int& wrote, bool nan = false)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.prepare (SR); e.setSettings (s);
            const int blk = 256, n = (int) (SR * 2) / blk * blk;
            std::vector<float> m (blk), mr (blk), el (blk), er (blk);
            e.setEnsembleOutputs (el.data(), er.data());
            for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            M.assign ((size_t) n, 0.0f); S.assign ((size_t) n, 0.0f); wrote = 0;
            for (int pos = 0; pos < n; pos += blk)
            {
                if (pos == (int) SR) for (int k : { 24, 28, 31 }) e.noteOff (Engine::kUpper, k);
                std::fill (el.begin(), el.end(), 0.0f); std::fill (er.begin(), er.end(), 0.0f);
                e.render (m.data(), blk, t, nullptr, nullptr, mr.data());
                const bool w = e.ensembleWrote(); wrote += w ? 1 : 0;
                for (int i = 0; i < blk; ++i) { M[(size_t) (pos + i)] = m[(size_t) i]; S[(size_t) (pos + i)] = w ? el[(size_t) i] + er[(size_t) i] : 0.0f; }
            }
            (void) nan;
        };
        auto rms = [] (const std::vector<float>& x) { double a = 0; for (float v : x) a += (double) v * v; return std::sqrt (a / (double) x.size()); };
        auto finite = [] (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; };
        std::vector<float> m0, s0, m1, s1; int w0 = 0, w1 = 0;
        Settings base; base.voice[5] = 1.0f;
        run (base, m0, s0, w0);
        bool same = true;
        // the strings' own model (2026-12-22): the Symphonic Strings, or the Freeman
        {
            Settings a = base; a.stringsModel = 1; a.h25Strings = 2;
            run (a, m1, s1, w1);
            same = m0.size() == m1.size(); for (size_t i = 0; same && i < m0.size(); ++i) same = m0[i] == m1[i];
            CHECK (same && w1 > 0 && rms (s1) > 1.0e-3, "Strings model Symphonic: the Viola sounds through the Ensemble, the organ bit-identical");
            Settings f = base; f.stringsModel = 0; f.stringVoices = 1;
            run (f, m1, s1, w1);
            same = m0.size() == m1.size(); for (size_t i = 0; same && i < m0.size(); ++i) same = m0[i] == m1[i];
            CHECK (! same, "Strings model Freeman: the Freeman's Low sounds");
        }
        // the D575 Choir: through the Ensemble only; the organ itself untouched
        {
            Settings c = base; c.choirMask = 1;
            run (c, m1, s1, w1);
            same = m0.size() == m1.size(); for (size_t i = 0; same && i < m0.size(); ++i) same = m0[i] == m1[i];
            CHECK (same && w1 > 0 && rms (s1) > 1.0e-3 && finite (s1), "Upper Choir: sounds from the Ensemble only, the organ bit-identical");
        }
        // its vowel: the Upper and the Lower Choir change it on a keyboard's first key only, so a chord whose notes land
        // a few milliseconds apart and a legato line keep theirs; the Solo Voice on every new key (D575 Description p.7)
        {
            auto steps = [&] (unsigned mask, int man, bool otherHeld)
            {
                Settings c = base; c.choirMask = mask;
                Engine e; e.prepare (SR); e.setSettings (c);
                std::vector<float> o (480);
                std::string seen;
                auto go = [&] { e.render (o.data(), 480); seen += (char) ('0' + e.choirVowel()); };   // 10 ms
                if (otherHeld) { e.noteOn (1 - man, 10); e.render (o.data(), 480); }
                for (int k : { 24, 28, 31 }) { e.noteOn (man, k); go(); }        // a chord, note by note
                e.noteOn (man, 36); e.noteOff (man, 24); go();                     // legato
                for (int k : { 28, 31, 36 }) e.noteOff (man, k);
                go();                                                              // all up: it stays
                e.noteOn (man, 24); go();                                          // played again: the next
                return seen;
            };
            const std::string up = steps (1, Engine::kUpper, false), low = steps (2, Engine::kLower, false), solo = steps (4, Engine::kUpper, false), other = steps (1, Engine::kUpper, true);
            CHECK (up == "000001", "Upper Choir: one vowel for a chord and a legato line, the next after all keys are up (%s)", up.c_str());
            CHECK (low == "000001", "Lower Choir: the same (%s)", low.c_str());
            CHECK (other == "000001", "Upper Choir: the lower keyboard's keys do not hold its vowel (%s)", other.c_str());
            CHECK (solo == "012334", "Solo Voice: a new vowel on every new key (%s)", solo.c_str());
            // a vowel held: the same through chords, legato and the Solo Voice; let go, the turns go on from it
            for (int hold = 1; hold <= 6; ++hold)
            {
                Settings c = base; c.choirMask = 7; c.choirVowel = hold;
                Engine e; e.prepare (SR); e.setSettings (c);
                std::vector<float> o (480);
                bool stays = e.choirVowel() == hold - 1;
                for (int k = 20; k < 32; ++k)
                {
                    e.noteOn (Engine::kUpper, k); e.noteOn (Engine::kLower, k - 12); e.render (o.data(), 480);
                    stays = stays && e.choirVowel() == hold - 1;
                    e.noteOff (Engine::kUpper, k); e.noteOff (Engine::kLower, k - 12); e.render (o.data(), 480);
                }
                c.choirVowel = 0; e.setSettings (c); e.render (o.data(), 480);
                const bool same = e.choirVowel() == hold - 1;
                e.noteOn (Engine::kUpper, 24); e.render (o.data(), 480);
                CHECK (stays && same && e.choirVowel() == hold % 6, "Choir: %s held, then the next in turn", lowrey::ChoirD575::kVowelNames[hold - 1]);
            }
        }
        // the whole section off: every Symphonizer voice and cancel lit, the organ exactly as alone
        for (int sm = 0; sm < 2; ++sm)
        {
            Settings x = base; x.symphOn = false; x.synth.volume = 1.0f; x.synth.ensemble = 1.0f; x.synthCancel = true; x.stringVoices = 3;
            x.h25Strings = 31; x.stringsModel = sm; x.stringCancelLower = true; x.choirMask = 7;
            run (x, m1, s1, w1);
            same = m0.size() == m1.size(); for (size_t i = 0; same && i < m0.size(); ++i) same = m0[i] == m1[i];
            CHECK (same && w1 == 0, sm == 0 ? "Symphonizers off (Freeman strings): everything lit, the organ bit-identical"
                                            : "Symphonizers off (Symphonic Strings): everything lit, the organ bit-identical");
        }
        // the synthesizer's Ensemble send: into the Ensemble's speakers
        {
            Settings x = base; x.voice[5] = 0.0f; x.synth.volume = 0.7f; x.synth.ensemble = 1.0f;
            run (x, m1, s1, w1);
            CHECK (w1 > 0 && rms (s1) > 1.0e-4 && finite (s1), "Synth Ensemble send: the synthesizer also into the Ensemble");
        }
        // the Symphonic Strings: only through the Ensemble (its speakers), the organ untouched
        Settings st = base; st.stringsModel = 1; st.h25Strings = 7;   // the strings have their own model
        run (st, m1, s1, w1);
        same = true; for (size_t i = 0; same && i < m0.size(); ++i) same = m0[i] == m1[i];
        CHECK (same && rms (s1) > 1.0e-3 && finite (s1), "H25-4 Symphonic Strings: heard only through the Ensemble's speakers (the organ's own output bit-identical)");
        // the TGS's filters on the same strings (owner, 2026-12-26)
        {
            Settings tg = st; tg.stringsSet = 1;
            std::vector<float> m2, s2; int w2 = 0;
            run (tg, m2, s2, w2);
            bool organ = m0.size() == m2.size(); for (size_t i = 0; organ && i < m0.size(); ++i) organ = m0[i] == m2[i];
            const double db = 20.0 * std::log10 (rms (s2) / rms (s1));
            CHECK (organ && finite (s2) && std::fabs (db) < 4.0, "TGS strings: only through the Ensemble, about as loud as the H25-4's (%+.1f dB)", db);
            // one filter per voice: the Viola keeps its level over the keyboard, where the H25-4's falls towards the treble
            auto level = [&] (int set, int key)
            {
                lowrey::SymphonicStringsH25 v; v.prepare (48000.0); v.set (1u << lowrey::SymphonicStringsH25::Viola8Up, 0.0f, 1.0f, 0.5f, set);
                lowrey::ToneGenerator gen; gen.prepare (48000.0);
                bool up[61] {}, down[61] {}; up[key] = true;
                double sum = 0.0;
                for (int n = 0; n < 24000; ++n)
                {
                    if (n % 64 == 0) v.neededTones (up, down, [] (int) {});
                    gen.tick (1.0);
                    const double x = v.process (up, down, gen.sq);
                    if (n >= 12000) sum += x * x;
                }
                return 10.0 * std::log10 (sum / 12000.0);
            };
            double lo = 1e9, hi = -1e9; for (int k = 0; k <= 60; k += 12) { const double l = level (1, k); lo = std::min (lo, l); hi = std::max (hi, l); }
            const double fall = level (0, 0) - level (0, 60);
            CHECK (hi - lo < 6.0 && fall > 10.0, "TGS strings: C2 to C7 within %.1f dB (the H25-4's fall %.1f dB)", hi - lo, fall);
            // the Cotillion's (D575): a sawtooth of the key's own footages, so the Viola has the even harmonics the others' squares lack
            Settings co = st; co.stringsSet = 2;
            std::vector<float> m3, s3; int w3 = 0;
            run (co, m3, s3, w3);
            organ = m0.size() == m3.size(); for (size_t i = 0; organ && i < m0.size(); ++i) organ = m0[i] == m3[i];
            const double cdb = 20.0 * std::log10 (rms (s3) / rms (s1));
            CHECK (organ && finite (s3) && std::fabs (cdb) < 4.0, "Cotillion strings: only through the Ensemble, about as loud as the H25-4's (%+.1f dB)", cdb);
            auto second = [&] (int set)
            {
                lowrey::SymphonicStringsH25 v; v.prepare (48000.0); v.set (1u << lowrey::SymphonicStringsH25::Viola8Up, 0.0f, 1.0f, 0.5f, set);
                lowrey::ToneGenerator gen; gen.prepare (48000.0);
                bool up[61] {}, down[61] {}; up[24] = true;
                const double f = 65.406 * 4.0;
                std::complex<double> h[2] {};
                for (int n = 0; n < 60000; ++n)
                {
                    if (n % 64 == 0) v.neededTones (up, down, [] (int) {});
                    gen.tick (1.0);
                    const double x = v.process (up, down, gen.sq), w = n < 12000 ? 0.0 : 0.5 - 0.5 * std::cos (2.0 * 3.141592653589793 * (n - 12000) / 48000.0);
                    for (int i = 0; i < 2; ++i) h[i] += x * w * std::polar (1.0, -2.0 * 3.141592653589793 * f * (i + 1) * n / 48000.0);
                }
                return 20.0 * std::log10 (std::abs (h[1]) / std::abs (h[0]));
            };
            const double h2 = second (2), h2sq = second (0);
            CHECK (h2 > h2sq + 6.0, "Cotillion strings: a sawtooth, its second harmonic %.1f dB from the first (the H25-4's %.1f dB)", h2, h2sq);
            // changing the strings while a chord sounds: no jump larger than the three make by themselves in the same two seconds; both manuals apart add up to both together
            lowrey::SymphonicStringsH25 a, b, still[3]; for (auto* v : { &a, &b, &still[0], &still[1], &still[2] }) v->prepare (48000.0);
            float lastStill[3] {};
            lowrey::ToneGenerator gen; gen.prepare (48000.0);
            bool up[61] {}, down[61] {}; up[24] = up[28] = up[31] = down[12] = down[19] = true;
            double steady = 0.0, change = 0.0, sumErr = 0.0; float last = 0.0f;
            for (int n = 0; n < 96000; ++n)
            {
                if (n % 64 == 0)
                {
                    for (int i = 0; i < 3; ++i) { still[i].set (31u, 0.3f, 1.0f, 0.5f, i); still[i].neededTones (up, down, [] (int) {}); }
                    for (auto* v : { &a, &b }) { v->set (31u, 0.3f, 1.0f, 0.5f, (n / 12032) % 3); v->neededTones (up, down, [] (int) {}); }
                }
                gen.tick (1.0);
                float low = 0.0f;
                const float x = a.process (up, down, gen.sq), y = b.process (up, down, gen.sq, &low);
                sumErr = std::max (sumErr, (double) std::fabs (x - (y + low)));
                change = std::max (change, (double) std::fabs (x - last)); last = x;
                for (int i = 0; i < 3; ++i)
                {
                    const float s = still[i].process (up, down, gen.sq);
                    steady = std::max (steady, (double) std::fabs (s - lastStill[i])); lastStill[i] = s;
                }
            }
            CHECK (change < steady * 1.05, "Symphonic, TGS and Cotillion strings: switching between them under a chord makes no click (step %.4f, playing %.4f)", change, steady);
            CHECK (sumErr < 1.0e-5, "Symphonic Strings: the two manuals apart add up to both together (%.1e)", sumErr);
        }
    }

    // ------------------------------------------------ the chorus in stereo (2026-12-20): Main left, Leslie right
    {
        // whole organ and Line; chorus plan: 0 off, 1 on, 2 on then off at 1 s; stereo asked or not
        auto run = [] (bool lineMode, int plan, bool stereo, std::vector<float>& L, std::vector<float>& R, bool withR = true)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.prepare (SR);
            Settings s; s.voice[5] = 1.0f; s.chorusOn = plan != 0; s.chorusStereo = stereo; e.setSettings (s);
            for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            for (int k : { 12, 16 }) e.noteOn (Engine::kLower, k);
            const int n = (int) (SR * 4), blk = 256;
            L.assign ((size_t) n, 0.0f); R.assign ((size_t) n, 0.0f);
            std::vector<float> g (blk), gR (blk), m (blk), mR (blk);
            for (int pos = 0; pos < n; pos += blk)
            {
                if (plan == 2 && pos <= (int) SR && pos + blk > (int) SR) { s.chorusOn = false; e.setSettings (s); }
                if (lineMode) e.render (m.data(), blk, t, g.data(), nullptr, withR ? mR.data() : nullptr, withR ? gR.data() : nullptr);
                else          e.render (m.data(), blk, t, nullptr, nullptr, withR ? mR.data() : nullptr);
                for (int i = 0; i < blk; ++i)
                {
                    L[(size_t) (pos + i)] = m[(size_t) i] + (lineMode ? g[(size_t) i] : 0.0f);
                    R[(size_t) (pos + i)] = withR ? mR[(size_t) i] + (lineMode ? gR[(size_t) i] : 0.0f) : L[(size_t) (pos + i)];
                }
            }
            return e.chorusStereoRunning();
        };
        for (bool lineMode : { false, true })
        {
            const char* where = lineMode ? "Line" : "whole organ";
            std::vector<float> L0, R0, L1, R1;
            // chorus off, stereo asked: both sides the old mono, bit for bit
            run (lineMode, 0, false, L0, R0, false);
            run (lineMode, 0, true, L1, R1);
            CHECK (L0 == L1 && R1 == L1, "Stereo chorus, %s: chorus off gives the mono organ on both sides, bit for bit", where);
            // chorus on without stereo (Leslie Int.): the old mono chorus on both sides
            run (lineMode, 1, false, L0, R0, false);
            run (lineMode, 1, false, L1, R1);
            CHECK (L0 == L1 && R1 == L1, "Stereo chorus, %s: chorus on in mono (Leslie Int.) unchanged, bit for bit", where);
            // chorus on in stereo: the sides differ (the side well under the middle, not silent)
            run (lineMode, 1, true, L1, R1);
            double side = 0, mid = 0;
            bool finite = true;
            for (size_t i = (size_t) SR; i < L1.size(); ++i)
            {
                const double a = L1[i], b = R1[i];
                finite = finite && std::isfinite (a) && std::isfinite (b);
                side += (a - b) * (a - b); mid += (a + b) * (a + b);
            }
            const double sideDb = 10 * std::log10 (side / std::max (mid, 1e-30));
            std::printf ("info: stereo chorus, %s: side %.1f dB under the middle\n", where, -sideDb);
            CHECK (finite && sideDb > -20.0 && sideDb < -3.0, "Stereo chorus, %s: Main and Leslie phasers apart", where);
            // on, then off at 1 s: after the fade and the second chain's 2 s the sides are equal again
            const bool still = run (lineMode, 2, true, L1, R1);
            size_t lastDiff = 0;
            for (size_t i = 0; i < L1.size(); ++i) if (L1[i] != R1[i]) lastDiff = i;
            std::printf ("info: stereo chorus, %s: sides equal again from %.2f s (chorus off at 1 s)\n", where, lastDiff / SR);
            // the sides may stay a few LSB apart until the second chain stops: 1 s + the chorus fade + its
            // 2 s tail (macOS, whose libm differs, got 3.23 s on 2026-12-22; Linux meets at 2.1 s)
            CHECK (! still && lastDiff < (size_t) (SR * 3.4), "Stereo chorus, %s: switched off, both sides meet again and the second chain stops", where);
        }
    }

    // ------------------------------------------------ one pre-amp per manual (2026-12-23)
    {
        // Drive at its top and the shoe nearly closed (it comes after the pre-amps, so the power amp stays
        // linear): the two manuals together are the sum of each one alone. One pre-amp on their sum: -10 dB or so.
        auto run = [] (bool upper, bool lower)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.setDriveDb (24.0f); t.prepare (SR);
            Settings s; s.driveDb = 24.0f; s.voice[5] = 1.0f; s.voice[kVoiceGreatBase + 1] = 1.0f;
            e.setSettings (s); e.setExpression (0.0f);
            if (upper) for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            if (lower) for (int k : { 12, 16, 19 }) e.noteOn (Engine::kLower, k);
            std::vector<float> o ((size_t) SR), m (256);
            for (size_t pos = 0; pos + 256 <= o.size(); pos += 256) { e.render (m.data(), 256, t); std::copy (m.begin(), m.end(), o.begin() + (long) pos); }
            return o;
        };
        const auto u = run (true, false), l = run (false, true), both = run (true, true);
        double err = 0, ref = 0;
        for (size_t i = (size_t) (SR * 0.5); i < both.size(); ++i) { const double d = both[i] - (double) u[i] - l[i]; err += d * d; ref += (double) both[i] * both[i]; }
        const double db = 10 * std::log10 ((err + 1e-30) / (ref + 1e-30));
        std::printf ("info: Drive +24, both manuals against each alone: %.1f dB\n", db);
        CHECK (ref > 1e-6 && db < -30.0, "Pre-amps: at full Drive one manual does not distort the other (%.1f dB)", db);
    }

    // ------------------------------------------------ the tabs' paths: each connection once, at the sum of its tabs' gains
    {
      for (int generator = 0; generator < kNumGenerators; ++generator)
      {
        auto paths = std::make_unique<TabPaths> (generator);
        std::mt19937 rng (3);
        std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        float worst = 0.0f;
        for (int round = 0; round < 200; ++round)
        {
            float level[kNumVoices], collector[kNumCollectors];
            for (auto& x : level) x = rng() % 2 != 0 ? 0.5f + u (rng) * 0.5f : 0.0f;
            for (auto& x : collector) x = u (rng);
            float tabByTab[2][kNumChassisInputs] {}, byPath[2][kNumChassisInputs] {};
            forEachLink (generator, [&] (int voice, int manual, int from, int to, float gain) { tabByTab[manual][to] += level[voice] * gain * collector[from]; });
            paths->setLevels (level);
            paths->run (collector, [&] (int manual, int input, float x) { byPath[manual][input] += x; });
            for (int m = 0; m < 2; ++m)
                for (int i = 0; i < kNumChassisInputs; ++i) worst = std::max (worst, std::fabs (tabByTab[m][i] - byPath[m][i]));
        }
        CHECK (paths->count() < TabPaths::kNumLinks && worst < 1.0e-6f,
               "Tabs' paths, generator %d: %d connections of the voice table on %d paths, the same inputs as tab by tab (max diff %.1e)",
               generator, TabPaths::kNumLinks, paths->count(), (double) worst);
      }
    }

    // ------------------------------------------------ the two amplifiers (2026-12-20): Main / Leslie rockers
    {
        // Swell: Flute 8' (a flute) + Trumpet 8' (a reed); Great: Melodia 8'. Leslie amplifier in L, Main in R.
        auto run = [] (int sw, int gr, int tib, int reed, std::vector<float>& A, std::vector<float>& B, bool& mainRan, bool brass = false, bool builtIn = false)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.prepare (SR);
            Settings s; s.voice[5] = 1.0f; s.voice[8] = 1.0f; s.voice[kVoiceGreatBase + 1] = 1.0f;
            s.stereo[0] = sw; s.stereo[1] = gr; s.stereo[2] = tib; s.stereo[3] = reed;
            s.chorusStereo = ! builtIn;
            if (builtIn) e.setExpression (0.35f);   // the shoe half closed: its bass boost is in
            if (brass) s.synth.volume = 0.7f;
            e.setSettings (s);
            for (int k : { 24, 28, 31 }) e.noteOn (Engine::kUpper, k);
            for (int k : { 12, 16 }) e.noteOn (Engine::kLower, k);
            const int blk = 256, n = (int) (SR * 1.5) / blk * blk;
            A.assign ((size_t) n, 0.0f); B.assign ((size_t) n, 0.0f);
            std::vector<float> m (blk), mR (blk);
            mainRan = false;
            for (int pos = 0; pos < n; pos += blk)
            {
                e.render (m.data(), blk, t, nullptr, nullptr, mR.data());
                mainRan = mainRan || e.mainAmpRunning();
                for (int i = 0; i < blk; ++i) { A[(size_t) (pos + i)] = m[(size_t) i]; B[(size_t) (pos + i)] = mR[(size_t) i]; }
            }
        };
        auto rmsOf = [] (const std::vector<float>& x) { double a = 0; for (size_t i = (size_t) (SR * 0.5); i < x.size(); ++i) a += (double) x[i] * x[i]; return std::sqrt (a / (double) (x.size() - (size_t) (SR * 0.5))); };
        const int L = Settings::kAmpLeslie, M = Settings::kAmpMain, Bo = Settings::kAmpBoth;
        std::vector<float> a0, b0, a1, b1;
        bool ran = false;
        run (Bo, Bo, Bo, Bo, a0, b0, ran);
        CHECK (! ran && a0 == b0, "Two amplifiers: every rocker at Both (the neutral), the Main amplifier stays idle (one amplifier, as before)");
        {
            // outside the built-in Leslie, every rocker at Leslie is strict: the Leslie side as it was, the Main side silent
            std::vector<float> aL, bL;
            bool ranL = false;
            run (L, L, L, L, aL, bL, ranL);
            { double md = 0; for (size_t i = (size_t) (SR * 0.5); i < aL.size(); ++i) md = std::max (md, (double) std::fabs (aL[i] - a0[i]));
              std::printf ("info: all Leslie outside: ran %d, Leslie-side max diff %.3g, Main side rms %.3g\n", (int) ranL, md, rmsOf (bL)); }
            CHECK (ranL && aL == a0 && rmsOf (bL) < 1.0e-6, "Two amplifiers: every rocker at Leslie, outside the Leslie: the Leslie side as in the neutral, the Main side silent");
        }
        // the Swell on the Main, the Great on the Leslie (the family rockers at Both leave it to them)
        std::vector<float> aG, bG, aS, bS;
        run (M, L, Bo, Bo, aS, bS, ran);
        const double sMainL = rmsOf (aS), sMainM = rmsOf (bS);
        run (L, M, Bo, Bo, aG, bG, ran);
        const double gMainL = rmsOf (aG), gMainM = rmsOf (bG);
        std::printf ("info: Swell on Main: Leslie amp %.1f dB, Main amp %.1f dB; Great on Main: Leslie %.1f dB, Main %.1f dB\n",
                     20 * std::log10 (sMainL), 20 * std::log10 (sMainM), 20 * std::log10 (gMainL), 20 * std::log10 (gMainM));
        CHECK (ran && sMainL > 1e-4 && sMainM > 1e-4 && std::abs (sMainL - sMainM) > 0.1 * std::max (sMainL, sMainM)
               && std::abs (gMainL - sMainM) < 0.2 * sMainM && std::abs (gMainM - sMainL) < 0.2 * sMainL,
               "Two amplifiers: Main/Leslie Swell and Great send each manual to its own amplifier");
        // manual and family rockers that disagree (Main and Leslie) give both: the same on the two amplifiers
        run (M, M, L, L, a1, b1, ran);
        double diff = 0; for (size_t i = (size_t) (SR * 0.5); i < a1.size(); ++i) diff = std::max (diff, (double) std::fabs (a1[i] - b1[i]));
        CHECK (ran && diff < 1e-4 && rmsOf (a1) > 1e-4, "Two amplifiers: Main and Leslie rockers on the same source give it to both amplifiers alike (max diff %.1e)", diff);
        // the same with the built-in Leslie, where the Main amplifier's filters start from rest and not as a copy: until
        // 2026-12-23 they had no coefficients there, so the Main amplifier missed the bass boost of the expression shoe
        run (M, M, L, L, a1, b1, ran, false, true);
        diff = 0; for (size_t i = (size_t) SR; i < a1.size(); ++i) diff = std::max (diff, (double) std::fabs (a1[i] - b1[i]));
        CHECK (ran && diff < 1e-4 && rmsOf (a1) > 1e-4, "Two amplifiers: alike with the built-in Leslie too, the shoe half closed (max diff %.1e)", diff);
        // GAK: Tibia on the Main takes the flutes; Reeds on the Main the reeds (the manual rockers at Both)
        run (Bo, Bo, M, L, a1, b1, ran);
        const double tibL = rmsOf (a1), tibM = rmsOf (b1);
        run (Bo, Bo, L, M, a1, b1, ran);
        const double reedL = rmsOf (a1), reedM = rmsOf (b1);
        std::printf ("info: Tibia on Main: Leslie %.1f dB, Main %.1f dB; Reeds on Main: Leslie %.1f dB, Main %.1f dB\n",
                     20 * std::log10 (tibL), 20 * std::log10 (tibM), 20 * std::log10 (reedL), 20 * std::log10 (reedM));
        CHECK (tibM > 1e-4 && reedM > 1e-4 && std::abs (tibM - reedM) > 0.1 * std::max (tibM, reedM),
               "Two amplifiers: GAK Tibia and Reeds rockers split the flutes from the reeds");
        // the synthesizer: with the built-in Leslie, to the Main when the Main amplifier is in use; outside it, with
        // the keyboard that plays it (here the Swell, on the Leslie side)
        std::vector<float> aB, bB, aN, bN;
        run (L, M, Bo, Bo, aN, bN, ran, false, true);
        run (L, M, Bo, Bo, aB, bB, ran, true, true);
        const double brassM = rmsOf (bB) - rmsOf (bN), brassL = rmsOf (aB) - rmsOf (aN);
        CHECK (brassM > 1e-4 && std::abs (brassL) < 0.05 * brassM, "Two amplifiers: the brass plays through the Main amplifier (GAK25H)");
        run (L, M, Bo, Bo, aB, bB, ran, true);
        const double outM = rmsOf (bB) - gMainM, outL = rmsOf (aB) - gMainL;
        CHECK (outL > 1e-4 && std::abs (outM) < 0.05 * outL, "External: the synthesizer goes with the keyboard that plays it");
        // owner, 2026-12-21 ("the L/R on External does nothing, everything is in the centre"): one rocker
        // moved alone, the others at Both (Centre): that manual alone leaves the middle. Swell Main (Left):
        // the Leslie (right) side has only the Great; Swell Leslie (Right): the Main (left) side has only
        // the Great; the two are the same Great
        {
            std::vector<float> aL1, bL1, aR1, bR1;
            run (M, Bo, Bo, Bo, aL1, bL1, ran);
            run (L, Bo, Bo, Bo, aR1, bR1, ran);
            double greatDiff = 0, sideDiff = 0;
            for (size_t i = (size_t) (SR * 0.5); i < aL1.size(); ++i)
            {
                greatDiff = std::max (greatDiff, (double) std::fabs (aL1[i] - bR1[i]));
                sideDiff = std::max (sideDiff, (double) std::fabs (aL1[i] - bL1[i]));
            }
            std::printf ("info: Swell alone panned: Great-only sides differ by %.2g, panned side vs other %.3g (rms Great %.3g, Swell+Great %.3g)\n",
                         greatDiff, sideDiff, rmsOf (aL1), rmsOf (bL1));
            CHECK (greatDiff < 1e-4 && sideDiff > 0.01 && rmsOf (bL1) > 1.2 * rmsOf (aL1),
                   "Two amplifiers: one rocker moved alone (the others at Both/Centre) takes its manual out of the middle");
        }
        // every output finite
        bool fin = true; for (auto* v : { &aS, &bS, &aG, &bG, &a1, &b1, &aB, &bB }) for (float x : *v) fin = fin && std::isfinite (x);
        CHECK (fin, "Two amplifiers: every output finite");
    }
    // External, owner, 2026-12-24: Left, Centre and Right mean the same for everything. A panned sound keeps its own side
    // as it is at the centre (one side of a stereo effect) and leaves the other; the pedal stays at the centre.
    {
        const int Le = Settings::kAmpMain, Ce = Settings::kAmpBoth, Ri = Settings::kAmpLeslie;
        const int blk = 256, n = (int) (SR * 1.5) / blk * blk;
        using Set = std::function<void (Settings&)>;
        // places: the Swell, Great, flutes and reeds rockers; 'then' (if any) from half way on, 'back' again after 0.25 s more
        struct Places { int p[4]; };
        auto run = [&] (const Set& set, int manual, Places a, std::vector<float>& L, std::vector<float>& R, const Places* then = nullptr, int length = 0)
        {
            Engine e; e.prepare (SR); tube::TubeAmp t; t.prepare (SR);
            Settings s; s.chorusStereo = true; set (s);
            for (int i = 0; i < 4; ++i) s.stereo[i] = a.p[i];
            e.setSettings (s);
            if (manual == Engine::kPedal) e.noteOn (manual, 5);
            else for (int k : { 24, 28, 31 }) e.noteOn (manual, k);
            if (length == 0) length = n;
            L.assign ((size_t) length, 0.0f); R.assign ((size_t) length, 0.0f);
            std::vector<float> m (blk), mR (blk), cl (blk), cr (blk);
            for (int pos = 0; pos < length; pos += blk)
            {
                if (then != nullptr && (pos == n / 2 / blk * blk || pos == (n / 2 + (int) SR / 4) / blk * blk))
                {
                    for (int i = 0; i < 4; ++i) s.stereo[i] = pos == n / 2 / blk * blk ? then->p[i] : a.p[i];
                    e.setSettings (s);
                }
                e.setEnsembleOutputs (cl.data(), cr.data());
                e.render (m.data(), blk, t, nullptr, nullptr, mR.data());
                const bool w = e.ensembleWrote(), two = e.mainAmpRunning();
                for (int i = 0; i < blk; ++i)
                {
                    L[(size_t) (pos + i)] = (two ? mR[(size_t) i] : m[(size_t) i]) + (w ? cl[(size_t) i] : 0.0f);
                    R[(size_t) (pos + i)] = m[(size_t) i] + (w ? cr[(size_t) i] : 0.0f);
                }
            }
        };
        auto level = [] (const std::vector<float>& x) { double a = 0; for (size_t i = x.size() / 2; i < x.size(); ++i) a = std::max (a, (double) std::fabs (x[i])); return a; };
        auto apart = [] (const std::vector<float>& x, const std::vector<float>& y, size_t from) { double d = 0; for (size_t i = from; i < x.size(); ++i) d = std::max (d, (double) std::fabs (x[i] - y[i])); return d; };
        const size_t half = (size_t) n / 2;
        struct Case { const char* name; int manual; bool flute; Set set; };
        const Case cases[] = {
            { "flute",                       Engine::kUpper, true,  [] (Settings& s) { s.voice[5] = 1; } },
            { "flute + chorus",              Engine::kUpper, true,  [] (Settings& s) { s.voice[5] = 1; s.chorusOn = true; } },
            { "flute + Ensemble",            Engine::kUpper, true,  [] (Settings& s) { s.voice[5] = 1; s.ensembleMode = 1; } },
            { "reed + Ensemble",             Engine::kUpper, false, [] (Settings& s) { s.voice[8] = 1; s.ensembleMode = 1; } },
            { "Great flute + Ensemble",      Engine::kLower, true,  [] (Settings& s) { s.voice[kVoiceGreatBase + 1] = 1; s.ensembleMode = 1; } },
            { "Freeman strings, upper",      Engine::kUpper, false, [] (Settings& s) { s.stringVoices = 3; s.stringManual = 1; s.stringChorus = true; } },
            { "Freeman strings, lower",      Engine::kLower, false, [] (Settings& s) { s.stringVoices = 3; s.stringManual = 0; s.stringChorus = true; } },
            { "Symphonic Strings, upper",    Engine::kUpper, false, [] (Settings& s) { s.stringsModel = 1; s.h25Strings = 31; } },
            { "Symphonic Strings, lower",    Engine::kLower, false, [] (Settings& s) { s.stringsModel = 1; s.h25Strings = 31; } },
            { "Choir, upper",                Engine::kUpper, false, [] (Settings& s) { s.choirMask = 7; } },
            { "Choir, lower",                Engine::kLower, false, [] (Settings& s) { s.choirMask = 7; } },
            { "synthesizer + Ensemble send", Engine::kUpper, false, [] (Settings& s) { s.synth.volume = 0.7f; s.synth.ensemble = 0.6f; s.synth.manual = 1; } },
            { "Wow Wow on Full",             Engine::kUpper, false, [] (Settings& s) { s.wowMode = 2; } },
            { "synthesizer on the Great",    Engine::kLower, false, [] (Settings& s) { s.synth.volume = 0.7f; s.synth.ensemble = 0.6f; s.synth.manual = 0; } },
        };
        for (const Case& c : cases)
        {
            std::vector<float> cl, cr, l, r;
            run (c.set, c.manual, { { Ce, Ce, Ce, Ce } }, cl, cr);
            const double whole = std::min (level (cl), level (cr));
            double side = 0, other = 0;
            const bool up = c.manual == Engine::kUpper;
            // by its keyboard's rocker, and by its family's
            const Places left[2] = { { { up ? Le : Ri, up ? Ri : Le, Ce, Ce } }, { { Ce, Ce, c.flute ? Le : Ri, c.flute ? Ri : Le } } };
            const Places right[2] = { { { up ? Ri : Le, up ? Le : Ri, Ce, Ce } }, { { Ce, Ce, c.flute ? Ri : Le, c.flute ? Le : Ri } } };
            for (int w = 0; w < 2; ++w)
            {
                run (c.set, c.manual, left[w], l, r);
                side = std::max (side, apart (l, cl, half)); other = std::max (other, level (r));
                run (c.set, c.manual, right[w], l, r);
                side = std::max (side, apart (r, cr, half)); other = std::max (other, level (l));
            }
            CHECK (whole > 1.0e-3 && side < 2.0e-4 && other < 2.0e-5, "External pan, %s: Left and Right keep that side of it and leave the other (level %.3f, its side %.1e, the other %.1e)",
                   c.name, whole, side, other);
        }
        // the pedal (and the synthesizer it plays) stays at the centre, whatever the rockers say
        for (bool synth : { false, true })
        {
            std::vector<float> cl, cr, l, r;
            const Set set = [synth] (Settings& s) { if (synth) { s.synth.volume = 0.7f; s.synth.ensemble = 0.6f; s.synth.manual = 2; } else s.pedBourdon = true; };
            run (set, Engine::kPedal, { { Ce, Ce, Ce, Ce } }, cl, cr);
            double worst = 0;
            for (Places p : { Places { { Le, Le, Le, Le } }, Places { { Ri, Ri, Ri, Ri } }, Places { { Le, Ri, Ce, Ce } } })
            {
                run (set, Engine::kPedal, p, l, r);
                worst = std::max ({ worst, apart (l, cl, half), apart (r, cr, half) });
            }
            CHECK (level (cl) > 1.0e-3 && worst < 2.0e-4, "External pan, %s: always at the centre (max diff %.1e)", synth ? "synthesizer on the pedals" : "pedal", worst);
        }
        // a rocker moved while it all sounds: no click, and back at the centre everything is as if it had not moved
        {
            const Set all = [] (Settings& s) { s.voice[5] = s.voice[8] = 1; s.ensembleMode = 1; s.stringsModel = 1; s.h25Strings = 31; s.choirMask = 7; };
            std::vector<float> cl, cr, l, r;
            const Places centre { { Ce, Ce, Ce, Ce } }, moved { { Le, Ri, Ce, Ce } };
            const int length = (int) (SR * 4) / blk * blk;
            run (all, Engine::kUpper, centre, cl, cr, nullptr, length);
            run (all, Engine::kUpper, centre, l, r, &moved, length);
            auto step = [] (const std::vector<float>& x, size_t a, size_t b) { double d = 0; for (size_t i = a + 2; i < b; ++i) d = std::max (d, (double) std::fabs (x[i] - 2.0f * x[i - 1] + x[i - 2])); return d; };
            const size_t a = half - 2048, b = half + (size_t) SR;
            const double steady = std::max (step (cl, a, b), step (cr, a, b)), moving = std::max (step (l, a, b), step (r, a, b));
            const double after = std::max (apart (l, cl, (size_t) (SR * 3.5)), apart (r, cr, (size_t) (SR * 3.5)));
            std::printf ("info: External pan moved while it sounds: sharpest corner %.4f (steady %.4f), back at the centre max diff %.1e\n", moving, steady, after);
            CHECK (moving < 1.1 * steady && after < 2.0e-4 && level (cl) > 0.01, "External pan: a rocker moved while it sounds does not click, and back at the centre nothing of it is left");
        }
    }
    // the built-in Leslie with the Main amplifier: its stationary speakers
    {
        auto play = [] (bool withMain, double& l, double& r)
        {
            leslie::LeslieEngine les; les.setInternal (true); les.setSpeed (leslie::LeslieEngine::Slow); les.prepare (SR);
            const int n = (int) SR, blk = 256;
            std::vector<float> a (blk), b (blk), L (blk), R (blk);
            double sl = 0, sr2 = 0; int cnt = 0; double ph = 0;
            for (int pos = 0; pos < n; pos += blk)
            {
                for (int i = 0; i < blk; ++i) { a[(size_t) i] = 0.0f; b[(size_t) i] = (float) (0.3 * std::sin (ph)); ph += 2 * 3.14159265358979 * 440.0 / SR; }
                les.process (a.data(), withMain ? b.data() : nullptr, L.data(), R.data(), blk);
                if (pos > n / 2) for (int i = 0; i < blk; ++i) { sl += (double) L[(size_t) i] * L[(size_t) i]; sr2 += (double) R[(size_t) i] * R[(size_t) i]; ++cnt; }
            }
            l = std::sqrt (sl / cnt); r = std::sqrt (sr2 / cnt);
        };
        double l0, r0, l1, r1;
        play (false, l0, r0);
        play (true, l1, r1);
        std::printf ("info: Internal, Main amplifier alone (440 Hz): none %.2g, stationary %.1f dB\n", l0, 20 * std::log10 (l1));
        CHECK (l0 == 0.0 && l1 > 0.05 && std::abs (l1 - r1) < 1e-6 * l1, "Built-in Leslie: the Main amplifier plays the stationary speakers, in the middle");
    }
    // owner, 2026-12-23: with the built-in Leslie nothing leaves the console but by a speaker, the Ensemble's
    // copies included: each side by stationary speakers of its own (the same as the Main amplifier's).
    // On External they are added as they are.
    {
        const int n = (int) SR / 2;
        std::vector<float> zero ((size_t) n, 0.0f), in ((size_t) n), soft ((size_t) n);
        uint32_t seed = 1; for (size_t i = 0; i < in.size(); ++i) { seed = seed * 1664525u + 1013904223u; in[i] = 0.2f * ((float) (seed >> 8) / 8388608.0f - 1.0f); soft[i] = 0.5f * in[in.size() - 1 - i]; }
        auto run = [&] (bool internal, const std::vector<float>& organ, const float* mainAmp, const float* cl, const float* cr, std::vector<float>& L, std::vector<float>& R)
        {
            leslie::LeslieEngine les; les.setInternal (internal); les.prepare (SR);
            L.assign ((size_t) n, 0.0f); R.assign ((size_t) n, 0.0f);
            les.process (organ.data(), mainAmp, L.data(), R.data(), n, cl, cr);
        };
        std::vector<float> l, r, ml, mr, ol, orr;
        run (true, zero, nullptr, in.data(), nullptr, l, r);
        run (true, zero, in.data(), nullptr, nullptr, ml, mr);
        CHECK (l == ml && std::all_of (r.begin(), r.end(), [] (float x) { return x == 0.0f; }), "Built-in Leslie: a chorus channel plays stationary speakers, on its own side only");
        run (true, soft, nullptr, in.data(), in.data(), l, r);
        run (true, soft, nullptr, nullptr, nullptr, ol, orr);
        double worst = 0; for (size_t i = 0; i < l.size(); ++i) worst = std::max (worst, (double) std::fabs (l[i] - (ol[i] + ml[i])));
        CHECK (worst < 1e-6, "Built-in Leslie: the chorus channels are added beside the rotor, which plays the same (%.2g)", worst);
        run (false, soft, nullptr, in.data(), nullptr, l, r);
        bool same = true; for (size_t i = 0; i < l.size(); ++i) same = same && l[i] == soft[i] + in[i] && r[i] == soft[i];
        CHECK (same, "External: the chorus channels are added as they are");
        // Internal, External, Internal again in silence: nothing of the earlier sound comes back
        leslie::LeslieEngine les; les.setInternal (true); les.prepare (SR); double back = 0;
        for (int part = 0; part < 3; ++part)
        {
            les.setInternal (part != 1);
            const auto& x = part < 2 ? in : zero;
            les.process (zero.data(), x.data(), l.data(), r.data(), n, x.data(), x.data());
        }
        for (float x : l) back = std::max (back, (double) std::fabs (x));
        CHECK (back == 0.0, "Back to the built-in Leslie: no leftover of the earlier sound in the stationary speakers (%.2g)", back);
    }
    // owner, 2026-12-23: in Line each keyboard leaves by its own output, with everything it plays: the
    // organ, its Ensemble, the strings, the Choir and the synthesizer. One keyboard is played at a time,
    // and the outputs of the other two stay silent.
    {
        struct Case { const char* name; int division; void (*set) (Settings&); };
        static const Case cases[] = {
            { "organ + chorus + Ensemble, upper", Engine::kUpper, [] (Settings& s) { s.voice[5] = s.voice[6] = 1; s.chorusOn = s.chorusStereo = true; s.ensembleMode = 1; } },
            { "organ + chorus + Ensemble, lower", Engine::kLower, [] (Settings& s) { s.voice[kVoiceGreatBase] = s.voice[kVoiceGreatBase + 2] = 1; s.chorusOn = s.chorusStereo = true; s.ensembleMode = 1; } },
            { "organ + Ensemble, pedal", Engine::kPedal, [] (Settings& s) { s.pedBourdon = true; s.ensembleMode = 1; } },
            { "Freeman + Ensemble, upper", Engine::kUpper, [] (Settings& s) { s.stringVoices = 3; s.stringManual = 1; s.ensembleMode = 1; } },
            { "Freeman + Ensemble, lower", Engine::kLower, [] (Settings& s) { s.stringVoices = 3; s.stringManual = 0; s.ensembleMode = 1; } },
            { "Symphonic Strings, upper", Engine::kUpper, [] (Settings& s) { s.stringsModel = 1; s.h25Strings = 31; } },
            { "Symphonic Strings, lower", Engine::kLower, [] (Settings& s) { s.stringsModel = 1; s.h25Strings = 31; } },
            { "Choir, upper", Engine::kUpper, [] (Settings& s) { s.choirMask = 7; } },
            { "Choir, lower", Engine::kLower, [] (Settings& s) { s.choirMask = 7; } },
            { "synthesizer + its Ensemble, upper", Engine::kUpper, [] (Settings& s) { s.synth.volume = 0.8f; s.synth.ensemble = 0.5f; s.synth.manual = 1; } },
            { "Wow Wow on Full", Engine::kUpper, [] (Settings& s) { s.wowMode = 2; } },
            { "synthesizer + its Ensemble, lower", Engine::kLower, [] (Settings& s) { s.synth.volume = 0.8f; s.synth.ensemble = 0.5f; s.synth.manual = 0; } },
            { "synthesizer + its Ensemble, pedal", Engine::kPedal, [] (Settings& s) { s.synth.volume = 0.8f; s.synth.ensemble = 0.5f; s.synth.manual = 2; } },
        };
        const int blk = 128, blocks = 200;
        for (const auto& c : cases)
            for (bool pedalOutput : { true, false })
            {
                Engine e, whole; tube::TubeAmp t, t2; t.prepare (SR); t2.prepare (SR); e.prepare (SR); whole.prepare (SR);
                Settings s; c.set (s); e.setSettings (s); whole.setSettings (s);
                std::vector<float> buf[14]; for (auto& b : buf) b.assign ((size_t) blk, 0.0f);
                auto at = [&buf] (int i) { return buf[i].data(); };
                e.setEnsembleOutputs (at (0), at (1), at (2), at (3), at (4), at (5));
                whole.setEnsembleOutputs (at (6), at (7));
                double peak[3] {}, worst = 0;   // Swell (upper), Great (lower), Pedal
                for (int k = 0; k < blocks; ++k)
                {
                    if (k == 4) { e.noteOn (c.division, c.division == Engine::kPedal ? 5 : 28); whole.noteOn (c.division, c.division == Engine::kPedal ? 5 : 28); }
                    e.render (at (8), blk, t, at (9), pedalOutput ? at (10) : nullptr, at (11), at (12));
                    whole.render (at (13), blk, t2);
                    const bool w = e.ensembleWrote();
                    for (size_t i = 0; i < (size_t) blk; ++i)
                    {
                        const float ens[3] = { w ? buf[0][i] : 0.0f, w ? buf[2][i] : 0.0f, w ? buf[4][i] : 0.0f };
                        const float ensR[3] = { w ? buf[1][i] : 0.0f, w ? buf[3][i] : 0.0f, w ? buf[5][i] : 0.0f };
                        const float dry[3] = { buf[8][i], buf[9][i], pedalOutput ? buf[10][i] : 0.0f }, dryR[3] = { buf[11][i], buf[12][i], dry[2] };
                        for (int o = 0; o < 3; ++o) peak[o] = std::max ({ peak[o], (double) std::fabs (dry[o]), (double) std::fabs (dryR[o]), (double) std::fabs (ens[o]), (double) std::fabs (ensR[o]) });
                        if (w && pedalOutput) worst = std::max (worst, (double) std::fabs (ens[0] + ens[1] + ens[2] - buf[6][i]));
                    }
                }
                const int own = c.division == Engine::kUpper ? 0 : c.division == Engine::kLower ? 1 : 2;
                if (pedalOutput)
                {
                    bool alone = peak[own] > 1.0e-3;
                    for (int o = 0; o < 3; ++o) alone = alone && (o == own || peak[o] < 1.0e-6);
                    CHECK (alone, "Line, %s: only on its own output (Swell %.2g, Great %.2g, Pedal %.2g)", c.name, peak[0], peak[1], peak[2]);
                    CHECK (worst < 1.0e-5, "Line, %s: the Ensembles of the three outputs add up to the whole one (%.2g)", c.name, worst);
                }
                else if (own == 2)
                    CHECK (peak[0] > 1.0e-3 && std::fabs (peak[0] - peak[1]) < 1.0e-6, "Line without the pedal output, %s: on both manuals' outputs alike (%.3g, %.3g)", c.name, peak[0], peak[1]);
            }
        // with an output of the Symphonizers' own (2026-12-26): the synthesizer, the strings and the Choir only there,
        // the organ and the Wow Wow where they were, and all the outputs together the same sound as without it
        for (const auto& c : cases)
        {
            const bool symph = std::strstr (c.name, "organ") == nullptr && std::strstr (c.name, "Wow") == nullptr;
            Engine e[2]; tube::TubeAmp t[2];
            Settings s; c.set (s);
            std::vector<float> ens[2][8], dry[2][7];
            for (int i = 0; i < 2; ++i)
            {
                t[i].prepare (SR); e[i].prepare (SR); e[i].setSettings (s);
                for (auto& b : ens[i]) b.assign ((size_t) blk, 0.0f);
                for (auto& b : dry[i]) b.assign ((size_t) blk, 0.0f);
                auto& n = ens[i];
                e[i].setEnsembleOutputs (n[0].data(), n[1].data(), n[2].data(), n[3].data(), n[4].data(), n[5].data(), n[6].data(), n[7].data());
            }
            double own = 0, others = 0, apart = 0, whole = 0;
            for (int k = 0; k < blocks; ++k)
            {
                double sum[2][128] {};
                for (int i = 0; i < 2; ++i)
                {
                    auto& d = dry[i];
                    if (k == 4) e[i].noteOn (c.division, c.division == Engine::kPedal ? 5 : 28);
                    e[i].render (d[0].data(), blk, t[i], d[1].data(), d[2].data(), d[3].data(), d[4].data(), i == 1 ? d[5].data() : nullptr);
                    const bool w = e[i].ensembleWrote();
                    for (size_t j = 0; j < (size_t) blk; ++j)
                    {
                        const double rest = (double) d[0][j] + d[1][j] + d[2][j] + (w ? (double) ens[i][0][j] + ens[i][2][j] + ens[i][4][j] : 0.0);
                        const double sy = i == 1 ? d[5][j] + (w ? (double) ens[i][6][j] : 0.0) : 0.0;
                        sum[i][j] = rest + sy;
                        if (i == 1) { own = std::max (own, std::fabs (sy)); others = std::max (others, std::fabs (rest)); }
                    }
                }
                for (int j = 0; j < blk; ++j) { apart = std::max (apart, std::fabs (sum[0][j] - sum[1][j])); whole = std::max (whole, std::fabs (sum[0][j])); }
            }
            CHECK (symph ? own > 1.0e-3 && others < 1.0e-6 : own < 1.0e-6 && others > 1.0e-3, "Line with the Symphonizer output, %s: %s (there %.2g, elsewhere %.2g)",
                   c.name, symph ? "only there" : "not there", own, others);
            CHECK (apart < 1.0e-5 * std::max (1.0, whole), "Line with the Symphonizer output, %s: the outputs add up to the same sound (%.2g of %.2g)", c.name, apart, whole);
        }
        // the synthesizer moved from one manual to the other while a chord is held: no step in either output
        {
            Engine e; tube::TubeAmp t; t.prepare (SR); e.prepare (SR);
            Settings s; s.synth.volume = 0.8f; s.synth.manual = 1; s.synth.aR = 1.0f; e.setSettings (s);
            std::vector<float> a ((size_t) blk), g ((size_t) blk), p ((size_t) blk); double before = 0, step = 0; float last[2] {};
            e.noteOn (Engine::kUpper, 12);
            for (int k = 0; k < 400; ++k)
            {
                if (k == 200) { s.synth.manual = 0; e.setSettings (s); }
                e.render (a.data(), blk, t, g.data(), p.data());
                for (size_t i = 0; i < (size_t) blk; ++i)
                {
                    const double d = std::max (std::fabs (a[i] - last[0]), std::fabs (g[i] - last[1]));
                    (k < 200 ? before : step) = std::max (k < 200 ? before : step, d); last[0] = a[i]; last[1] = g[i];
                }
            }
            CHECK (step <= before * 1.05, "Line: moving the synthesizer to the other manual while it sounds makes no step (%.3g, playing %.3g)", step, before);
        }
    }
    // owner, 2026-12-21: the stationary speakers in phase with the stopped Leslie (no comb). Impulse into
    // each amplifier alone, the rotor at rest facing the grille: the peak of the two responses'
    // cross-correlation within 3 samples of zero (it was 55 samples, 1.15 ms, before the alignment)
    for (int voicing : { leslie::Speakers::JensenIdeal, leslie::Speakers::Festival, leslie::Speakers::Unit14L, leslie::Speakers::Unit17L })
        for (double rate : { 44100.0, 48000.0, 96000.0 })
        {
            auto ir = [&] (bool main)
            {
                leslie::LeslieEngine les; les.setInternal (true); les.setSpeed (leslie::LeslieEngine::Stop);
                les.setSpeakerVoicing (voicing); les.prepare (rate);
                const int n = (int) (rate * 0.1);
                std::vector<float> a ((size_t) n, 0.0f), b ((size_t) n, 0.0f), L ((size_t) n), R ((size_t) n);
                (main ? b : a)[0] = 1.0f;
                les.process (a.data(), b.data(), L.data(), R.data(), n);
                return L;
            };
            const auto les = ir (false), st = ir (true);
            const int maxLag = (int) (rate * 0.003);
            int best = 0; double bestV = -1e30;
            for (int lag = -maxLag; lag <= maxLag; ++lag)
            {
                double acc = 0;
                for (size_t i = 0; i < les.size(); ++i)
                {
                    const long j = (long) i - lag;
                    if (j >= 0 && j < (long) st.size()) acc += (double) les[i] * st[(size_t) j];
                }
                if (acc > bestV) { bestV = acc; best = lag; }
            }
            const int scaled = (int) std::lround (best * 48000.0 / rate);
            std::printf ("info: stationary vs stopped Leslie (speaker %d, %.0f Hz): lag %d samples\n", voicing, rate, best);
            CHECK (bestV > 0.0 && std::abs (scaled) <= 3, "Built-in Leslie stopped: the stationary speakers in phase with the rotor (speaker %d, %.0f Hz, lag %d)", voicing, rate, best);
        }

    // ------------------------------------------------ Glide (Dwg. 6)
    {
        auto run = [] (Engine& e, double sec) { std::vector<float> x ((size_t) (SR * sec)); e.render (x.data(), (int) x.size()); };
        auto make = [] (bool vib, bool autoGlide)
        {
            auto e = std::make_unique<Engine>(); e->prepare (SR);
            Settings s; s.vibOn = vib; s.glideAuto = autoGlide; e->setSettings (s);
            return e;
        };
        // how far down, in percent of the stock depth
        auto percent = [] (const Engine& e) { return 100.0f * e.glideCents() / (float) Engine::glideDepth (false, 0); };
        {   // CONT, vibrato on: the 10 MFD vibrato capacitor sits on the line (23.5K x 10.5 uF)
            auto e = make (true, false);
            e->setGlideSwitch (true);  run (*e, 0.5);
            const float down = percent (*e);
            e->setGlideSwitch (false); run (*e, 0.25);
            const float tau = percent (*e);
            run (*e, 0.75);
            const float back = percent (*e);
            std::printf ("info: glide, vibrato on: %.1f %% of the depth down, %.1f after 0.25 s, %.2f after 1 s\n", down, tau, back);
            CHECK (down > 99.0f, "glide goes all the way down");
            CHECK (tau > 30.0f && tau < 44.0f, "glide with vibrato on returns with a 0.25 s time constant");
            CHECK (back < 2.0f, "glide with vibrato on is back in tune within 1 s");
        }
        {   // CONT, vibrato off: only 0.5 uF on the line, then the 12 ms soft start
            auto e = make (false, false);
            e->setGlideSwitch (true);  run (*e, 0.003);
            const float start = percent (*e);
            run (*e, 0.047);
            const float at50 = percent (*e);
            std::printf ("info: glide, vibrato off: %.1f %% of the depth at 3 ms, %.1f at 50 ms\n", start, at50);
            CHECK (start < 15.0f, "glide starts without a step (%.1f %% of the depth at 3 ms)", start);
            CHECK (at50 > 90.0f, "glide with vibrato off is down within 50 ms");
            run (*e, 0.05);
            e->setGlideSwitch (false); run (*e, 0.08);
            CHECK (percent (*e) < 2.0f, "glide with vibrato off is back in tune within 80 ms");
        }
        {   // AUTO: the 10 MFD glide capacitor charges while the switch is held
            auto e = make (false, true);
            e->setGlideSwitch (true); run (*e, 0.05);
            const float early = percent (*e);
            run (*e, 0.3);
            const float tau = percent (*e);
            run (*e, 0.85);
            const float late = percent (*e);
            std::printf ("info: auto glide: %.1f %% of the depth at 50 ms, %.1f at 0.35 s, %.2f at 1.2 s (switch held)\n", early, tau, late);
            CHECK (early > 80.0f, "auto glide drops at once");
            CHECK (tau > 30.0f && tau < 44.0f, "auto glide starts returning at once (10 MFD x 34.5K = 0.35 s)");
            CHECK (late < 5.0f, "auto glide is back in tune with the switch still held");
        }
        {   // Glide in the Vibrato position stops V67B, which also feeds the Swell Trem (Dwg. 6, p. 315)
            auto e = make (true, false);
            Settings s; s.vibOn = true; s.swellTrem = true; s.glideVibrato = true; e->setSettings (s);
            e->setGlideSwitch (true); run (*e, 0.15);
            const float held = e->vibOscAmp();
            e->setGlideSwitch (false); run (*e, 1.5);
            const float back = e->vibOscAmp();
            s.glideVibrato = false; e->setSettings (s);
            e->setGlideSwitch (true); run (*e, 0.15);
            const float normal = e->vibOscAmp();
            std::printf ("info: vibrato oscillator: %.3f with glide (Vibrato), %.3f 1.5 s after, %.3f with glide (Normal)\n", held, back, normal);
            CHECK (held < 0.01f, "glide in the Vibrato position stops the vibrato oscillator (and the Swell Trem)");
            CHECK (back > 0.95f, "the vibrato oscillator comes back after the glide");
            CHECK (normal > 0.99f, "glide in the Normal position leaves the vibrato oscillator running");
        }
    }

    // ------------------------------------------------ owner rules for the tabs (2026-12-01)
    {
        auto renderTabs = [] (std::initializer_list<int> voices, int key, double holdSec, double totalSec)
        {
            Engine e; e.prepare (SR); Settings s; for (int v : voices) s.voice[v] = 1.0f; s.swellVolFull = true; s.brillianceFull = true; e.setSettings (s);
            e.noteOn (Engine::kUpper, key);
            std::vector<float> x ((size_t) (totalSec * SR));
            const int hold = (int) (holdSec * SR);
            e.render (x.data(), hold); e.noteOff (Engine::kUpper, key); e.render (x.data() + hold, (int) x.size() - hold);
            return x;
        };
        auto rmsOf = [] (const std::vector<float>& x, double from, double to)
        {
            double a = 0; const size_t i0 = (size_t) (from * SR), i1 = std::min (x.size(), (size_t) (to * SR));
            for (size_t i = i0; i < i1; ++i) a += x[i] * x[i];
            return std::sqrt (a / (double) (i1 - i0));
        };
        const int A4 = 69 - kBaseMidi;
        const double soloAlone = rmsOf (renderTabs ({ 4 }, A4, 0.5, 0.5), 0.1, 0.5);
        const double str = rmsOf (renderTabs ({ 6 }, A4, 0.5, 0.5), 0.1, 0.5);
        const double strSolo = rmsOf (renderTabs ({ 6, 4 }, A4, 0.5, 0.5), 0.1, 0.5);
        std::printf ("info: Solo 8' alone %.5f, String 8' %.4f, String 8' + Solo 8' %.4f (%.1f dB)\n", soloAlone, str, strSolo, 20 * std::log10 (strSolo / str));
        CHECK (soloAlone < 1.0e-4, "Solo 8' alone makes no sound");
        CHECK (std::fabs (20 * std::log10 (strSolo / str) - 5.0) < 0.5, "Solo 8' raises String 8' by 5 dB");
        const struct { int solo, voice; double db; const char* name; } solos[] = {
            { 0, 1, 8.5, "16'" }, { 4, 5, 5.0, "8'" }, { 11, 12, 9.0, "4'" }, { 14, 15, 4.0, "2'" }, { 16, 17, 8.5, "5 1/3'-2 2/3'" } };
        for (const auto& t : solos)
        {
            const double up = rmsOf (renderTabs ({ t.voice, t.solo }, A4, 0.5, 0.5), 0.1, 0.5) / rmsOf (renderTabs ({ t.voice }, A4, 0.5, 0.5), 0.1, 0.5);
            CHECK (std::fabs (20 * std::log10 (up) - t.db) < 0.3, "Swell Solo %s: %+.2f dB (network: %+.1f)", t.name, 20 * std::log10 (up), t.db);
        }
        const double greatSolo = rmsOf (renderTabs ({ 6, kVoiceGreatBase }, A4, 0.5, 0.5), 0.1, 0.5);
        CHECK (std::fabs (greatSolo - str) < 0.02 * str, "Great Solo 8' does not touch the Swell");
        // Accomp 8' (2026-12-23): the level of the Great's 8' voices, no sound of its own; Solo 8' overrides it
        {
            auto great = [&] (std::initializer_list<int> voices, bool soft, int division)
            {
                Engine e; e.prepare (SR); Settings st; st.accompSoft = soft;
                for (int v : voices) st.voice[v] = 1.0f;
                e.setSettings (st);
                std::vector<float> settle (4800); e.render (settle.data(), (int) settle.size());
                std::vector<Ev> ev { { 0.0, division, 24, true } };
                return rmsOf (renderScore (e, ev, 0.6), 0.2, 0.6);
            };
            const int melodia = kVoiceGreatBase + 1, flute4 = kVoiceGreatBase + 11, solo8 = kVoiceGreatBase;
            const double step = 20 * std::log10 (great ({ melodia }, true, 1) / great ({ melodia }, false, 1));
            CHECK (std::fabs (step + 4.0) < 0.1, "Accomp Soft: Melodia 8' %.2f dB against Med.", step);
            CHECK (great ({}, true, 1) < 1.0e-4 && great ({}, false, 1) < 1.0e-4, "Accomp alone makes no sound");
            CHECK (std::fabs (20 * std::log10 (great ({ melodia, solo8 }, true, 1) / great ({ melodia, solo8 }, false, 1))) < 0.05, "Solo 8' down: Accomp does nothing");
            CHECK (great ({ flute4 }, true, 1) == great ({ flute4 }, false, 1), "Accomp leaves the Great's 4' alone");
            CHECK (great ({ 5 }, true, 0) == great ({ 5 }, false, 0), "Accomp leaves the Swell alone");
        }

        const double tcAlone = rmsOf (renderTabs ({ kVoiceToneColor }, A4, 0.5, 0.5), 0.1, 0.5);
        const double quint = rmsOf (renderTabs ({ kVoiceQuint }, A4, 0.5, 0.5), 0.1, 0.5);
        const double both = rmsOf (renderTabs ({ kVoiceQuint, kVoiceToneColor }, A4, 0.5, 0.5), 0.1, 0.5);
        std::printf ("info: Tone Color alone %.5f, Quint %.4f, Quint + Tone Color %.4f\n", tcAlone, quint, both);
        CHECK (tcAlone < 1.0e-4 && both > quint * 1.05, "Tone Color only sounds with Quint on");

        // Nazard 2 2/3': sounds alone, an octave above the Tone Color, at a level close to it
        {
            const auto nz = renderTabs ({ kVoiceNazard }, A4, 0.6, 0.6), tc = renderTabs ({ kVoiceQuint, kVoiceToneColor }, A4, 0.6, 0.6);
            const auto q = renderTabs ({ kVoiceQuint }, A4, 0.6, 0.6);
            std::vector<float> y (nz.begin() + 4800, nz.end());
            const double fz = measureFreq (y), want = 440.0 * std::pow (2.0, 19.0 / 12.0);
            const double nzR = rmsOf (nz, 0.1, 0.6), tcR = std::sqrt (std::max (0.0, std::pow (rmsOf (tc, 0.1, 0.6), 2) - std::pow (rmsOf (q, 0.1, 0.6), 2)));
            std::printf ("info: Nazard on A4 %.2f Hz (E6 = %.2f), level %.4f; Tone Color's own part about %.4f (%.1f dB)\n", fz, want, nzR, tcR, 20 * std::log10 (nzR / tcR));
            CHECK (std::fabs (1200 * std::log2 (fz / want)) < 3.0, "Nazard on A4 sounds E6, an octave and a fifth up");
            CHECK (nzR > 1.0e-3, "Nazard sounds without Quint");
            const double nzSolo = rmsOf (renderTabs ({ kVoiceNazard, kFamilySolo[FamSwMut] }, A4, 0.5, 0.5), 0.1, 0.5);
            CHECK (std::fabs (20 * std::log10 (nzSolo / rmsOf (nz, 0.1, 0.5)) - 8.5) < 0.5, "Solo 5 1/3'-2 2/3' raises the Nazard by 8.5 dB");
            // a folded key: A#5 through the 3400 coil sounds F7, not F6
            const auto top = renderTabs ({ kVoiceNazard }, 82 - kBaseMidi, 0.6, 0.6);
            std::vector<float> t2 (top.begin() + 4800, top.end());
            auto amp = [&] (double f) { const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                                        for (float v : t2) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2); };
            std::printf ("info: Nazard on A#5: F6 %.4f, F7 %.4f\n", amp (1396.9), amp (2793.8));
            CHECK (amp (2793.8) > 2.0 * amp (1396.9), "Nazard on A#5: the 3400 coil gives F7 (true pitch), not F6");
        }

        // Tone Color from A#5 up: through the coils (Dwg. 5A). Its own part = with Quint minus Quint alone.
        for (int midi = 81; midi <= 96; ++midi)
        {
            const auto both2 = renderTabs ({ kVoiceQuint, kVoiceToneColor }, midi - kBaseMidi, 0.6, 0.6), q2 = renderTabs ({ kVoiceQuint }, midi - kBaseMidi, 0.6, 0.6);
            auto amp = [&] (double f) { const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                                        for (size_t i = 4800; i < both2.size(); ++i) { const double s0 = both2[i] - q2[i] + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2) / (double) (both2.size() - 4800); };
            const int sounding = midi >= 94 ? midi - 12 : midi;
            const double f1 = 440.0 * std::pow (2.0, (sounding + 7 - 69) / 12.0), a1 = amp (f1), a2 = amp (2.0 * f1);
            std::printf ("info: Tone Color on MIDI %d: Quint pitch %.5f, octave above %.5f\n", midi, a1, a2);
            if (midi == 81) CHECK (a1 > a2, "Tone Color on A5: the Quint's pitch, no coil");
            else            CHECK (a2 > 1.5 * a1, "Tone Color on MIDI %d: the coil gives the octave above the Quint (2 2/3')", midi);
        }

        // String 8' = 8' + 4' collectors: the second harmonic is there (a lone square has none)
        {
            const auto x = renderTabs ({ 6 }, A4, 0.6, 0.6);
            std::vector<float> y (x.begin() + 4800, x.end());
            auto amp = [&] (double f) { const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                                        for (float v : y) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2); };
            CHECK (amp (880.0) > 0.3 * amp (440.0), "String 8' carries the 4' collector (strong 2nd harmonic)");
        }

        // No voice is a sawtooth: a reed takes the raw divider tone, whose even harmonics are weak
        // (h4 about -20 dB; a sawtooth has a quarter of the fundamental there, -12 dB).
        {
            Engine e; e.prepare (SR); Settings st; st.voice[kVoiceGreatBase + 6] = 1.0f; e.setSettings (st); // Great Trombone 8'
            const int C3 = 48 - kBaseMidi;
            e.noteOn (Engine::kLower, C3);
            std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size());
            std::vector<float> y (x.begin() + 4800, x.end());
            auto amp = [&] (double f) { const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                                        for (float v : y) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2); };
            const double r2 = amp (2 * 130.81) / amp (130.81), r3 = amp (3 * 130.81) / amp (130.81), r4 = amp (4 * 130.81) / amp (130.81);
            std::printf ("info: Great Trombone 8' on C3: h2/h1 %.3f (4' collector), h3/h1 %.3f, h4/h1 %.3f\n", r2, r3, r4);
            CHECK (r4 < 0.15 && r3 > 0.15, "Great Trombone 8' is filtered divider tones (8' + 4'), not a sawtooth (h4/h1 would be 0.25)");
            CHECK (r2 > 0.05, "Great Trombone 8' has its 4' collector (voice chart: 4' coll. to 600)");

            // groups 6-7 (B5..C7) take only the 8' on 1200, no 4' (owner, 2026-12-02)
            Engine t; t.prepare (SR); t.setSettings (st);
            t.noteOn (Engine::kLower, 84 - kBaseMidi); // C6, group 6
            t.render (x.data(), (int) x.size());
            y.assign (x.begin() + 4800, x.end());
            const double top2 = amp (2 * 1046.5) / amp (1046.5);
            std::printf ("info: Great Trombone 8' on C6: h2/h1 %.4f\n", top2);
            // what is left there is the divider's own even harmonic through the 1200 filter (about 0.05)
            CHECK (top2 < 0.07, "Great Trombone 8' has no 4' in groups 6-7 (only 8' on 1200)");
            CHECK (kVoices[kVoiceGreatBase + 6].comps[2].foot == F4 && kVoices[kVoiceGreatBase + 6].comps[2].groups == Grps (1, 5),
                   "Great Trombone 8': the 4' collector is wired to groups 1-5 only");
        }

        // Voice chart, lower manual: Diapason and French Horn share the flute part (8' groups 1-3
        // tied on the 425 filter, groups 4-7 as flute), but their 8' + 4' voicing collectors go to
        // different places (string amp vs 425 filter), so the two tabs must not sound the same.
        {
            CHECK (Grps (1, 3) == 7u && Grps (6, 7) == 96u, "group masks: Grps (1, 3) and Grps (6, 7)");
            auto great = [] (int voice)
            {
                Engine e; e.prepare (SR); Settings st; st.voice[voice] = 1.0f; e.setSettings (st);
                e.noteOn (Engine::kLower, 57 - kBaseMidi); // A3
                std::vector<float> x ((size_t) (SR * 0.3)); e.render (x.data(), (int) x.size());
                return x;
            };
            const auto d = great (kVoiceGreatBase + 2), h = great (kVoiceGreatBase + 7);
            double diff = 0, ref = 0;
            for (size_t i = 4800; i < d.size(); ++i) { diff += (d[i] - h[i]) * (d[i] - h[i]); ref += d[i] * d[i]; }
            CHECK (ref > 0 && diff > 0.05 * ref, "Diapason 8' and French Horn 8' differ (voicing collectors: string amp vs 425)");
        }

        // Chart note 3: every Great 8' voice has 4' content except Clarinet and Melodia.
        {
            auto h2h1 = [] (int voice)
            {
                Engine e; e.prepare (SR); Settings st; st.voice[voice] = 1.0f; e.setSettings (st);
                e.noteOn (Engine::kLower, 48 - kBaseMidi); // C3
                std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size());
                std::vector<float> y (x.begin() + 4800, x.end());
                auto amp = [&] (double f) { const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                                            for (float v : y) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; } return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2); };
                return amp (2 * 130.81) / amp (130.81);
            };
            const double cl = h2h1 (kVoiceGreatBase + 4), eh = h2h1 (kVoiceGreatBase + 8);
            std::printf ("info: Great Clarinet h2/h1 %.3f, English Horn h2/h1 %.3f\n", cl, eh);
            CHECK (cl < 0.2 && eh > 0.3, "Great Clarinet 8' has no 4' content, English Horn has (chart note 3)");
        }

        // Vox Humana 8' (Heritage Dwg. 5C): 4.7M || 50 pF against the English Horn's 100 pF, both into the
        // 1700 filter grid: about half the English Horn in the treble, more of the fundamental below 677 Hz.
        {
            auto harm = [] (int voice, int key, double f)
            {
                Engine e; e.prepare (SR); Settings st; st.voice[voice] = 1.0f; e.setSettings (st);
                e.noteOn (Engine::kLower, key - kBaseMidi);
                std::vector<float> x ((size_t) (SR * 0.5)); e.render (x.data(), (int) x.size());
                std::vector<float> y (x.begin() + 9600, x.end());
                const double w = 2 * 3.141592653589793 * f / SR, c = 2 * std::cos (w); double s1 = 0, s2 = 0;
                for (float v : y) { const double s0 = v + c * s1 - s2; s2 = s1; s1 = s0; }
                return std::sqrt (s1 * s1 + s2 * s2 - c * s1 * s2);
            };
            const int eh = kVoiceGreatBase + 8, vox = kVoiceGreatBase + 9;
            const double lowE = harm (eh, 48, 130.81), lowV = harm (vox, 48, 130.81);     // C3 fundamental
            const double hiE = harm (eh, 84, 1046.5 * 2), hiV = harm (vox, 84, 1046.5 * 2); // C6, 2nd harmonic
            std::printf ("info: Vox/E.Horn C3 fundamental %+.1f dB, C6 2nd harmonic %+.1f dB\n",
                         20 * std::log10 (lowV / lowE), 20 * std::log10 (hiV / hiE));
            CHECK (lowV > 1.5 * lowE, "Vox Humana keeps more fundamental than the English Horn (4.7M)");
            CHECK (hiV < 0.7 * hiE && hiV > 0.35 * hiE, "Vox Humana is about half the English Horn in the treble (50 vs 100 pF)");
        }

        // Harpsichord = String 8' routing + medium sustain from its effect tab
        const double strTail = rmsOf (renderTabs ({ 6 }, A4, 0.3, 0.8), 0.45, 0.6);
        const double hpsTail = rmsOf (renderTabs ({ kVoiceEffectBase + 1 }, A4, 0.3, 0.8), 0.45, 0.6);
        std::printf ("info: 150..300 ms after release: String 8' %.5f, Harpsichord %.4f\n", strTail, hpsTail);
        CHECK (strTail < 1.0e-4 && hpsTail > 0.002, "Harpsichord sustains after release, String 8' does not");
        Settings fx; fx.voice[kVoiceEffectBase + 2] = 1.0f; const Settings k = Engine::withEffectKeying (fx);
        CHECK (k.sustOn && k.sustLong && k.vibOn && k.vibHeavy && ! k.vibFast, "Vibra-Harp switches on Vib slow/heavy and long sustain");
    }

    // ------------------------------------------------ firing system: key buss, attack tube, neons (Dwg. 6)
    {
        // play events on the upper manual (Swell Flute 8') and read one firing point's tone level
        struct Step { double t; int key; bool on; };
        auto levelAt = [] (Settings s, std::vector<Step> steps, int key, double t, int division = Engine::kUpper)
        {
            Engine e; e.prepare (SR); s.voice[5] = 1.0f; e.setSettings (s);
            std::vector<float> x (48);
            double now = 0.0;
            for (const Step& st : steps)
            {
                if (st.t > t) break;
                for (; now + 0.001 <= st.t; now += 0.001) e.render (x.data(), 48);
                if (st.on) e.noteOn (division, st.key); else e.noteOff (division, st.key);
            }
            for (; now + 0.001 <= t; now += 0.001) e.render (x.data(), 48);
            return e.firingLevel (key);
        };
        auto dB = [] (double v) { return 20.0 * std::log10 (std::max (v, 1.0e-6)); };

        Settings slowSus; slowSus.attackSlow = true; slowSus.sustOn = true;
        // a released note keeps sustaining when the next key is played: only keys held down are on the buss
        const std::vector<Step> seq { { 0.0, 36, true }, { 0.40, 36, false }, { 0.45, 40, true } };
        const double before = levelAt (slowSus, seq, 36, 0.44), after = levelAt (slowSus, seq, 36, 0.50);
        const double alone = levelAt (slowSus, { { 0.0, 36, true }, { 0.40, 36, false } }, 36, 0.50);
        std::printf ("info: Slow attack + sustain, released note 5 ms before / 50 ms after the next key: %.1f / %.1f dB (%.1f dB without it)\n", dB (before), dB (after), dB (alone));
        CHECK (before > 0.5 && after > 0.95 * alone, "Slow attack does not cut a sustaining note when the next key is played");

        // the attack tube makes a new note grow from nothing
        Settings slow; slow.attackSlow = true;
        const std::vector<Step> one { { 0.0, 40, true } };
        // Heritage Dwg. 6A values (82K, grid back to -7.3 V): about 0.1 s, as in the Heritage demo recording
        const double a10 = levelAt (slow, one, 40, 0.010), a50 = levelAt (slow, one, 40, 0.05), a150 = levelAt (slow, one, 40, 0.15);
        std::printf ("info: Slow attack, one note: %.1f dB at 10 ms, %.1f dB at 50 ms, %.1f dB at 150 ms\n", dB (a10), dB (a50), dB (a150));
        CHECK (a10 < 0.35 && a50 > 0.1 && a50 < 0.8 && a150 > 0.9, "Slow attack swells a new note in over about 0.1 s");
        const double n10 = levelAt (Settings {}, one, 40, 0.010);
        CHECK (n10 > 0.85, "Normal attack is full within 10 ms (%.2f)", n10);

        // Swell Cancel kills the upper key buss; Swell to Great fires the same points from its own supply
        Settings cancel; cancel.swellCancel = true; cancel.s2gOn = true;
        const double upperCancelled = levelAt (cancel, one, 40, 0.1);
        const double coupled = levelAt (cancel, one, 40, 0.1, Engine::kLower);
        CHECK (upperCancelled < 0.01 && coupled > 0.4, "Swell Cancel silences the upper 8'-4'-2' but not Swell to Great (%.3f, %.3f)", upperCancelled, coupled);

        // sustain ends by fading into the neons' voltage: Med. after 0.65 s, Long after 2.4 s
        // (owner's recordings of a real organ)
        Settings med; med.sustOn = true;
        Settings lng = med; lng.sustLong = true;
        const std::vector<Step> tap { { 0.0, 40, true }, { 0.2, 40, false } };
        std::printf ("info: Medium sustain %.1f dB 0.3 s after release, Long %.1f dB 1.0 s after\n", dB (levelAt (med, tap, 40, 0.5)), dB (levelAt (lng, tap, 40, 1.2)));
        CHECK (levelAt (med, tap, 40, 0.75) > 0.003 && levelAt (med, tap, 40, 1.0) < 1.0e-5f, "Medium sustain ends about 0.65 s after the key is released");
        CHECK (levelAt (lng, tap, 40, 2.45) > 0.003 && levelAt (lng, tap, 40, 2.8) < 1.0e-5f, "Long sustain ends about 2.4 s after the key is released");
    }

    // ------------------------------------------------ Flute 8' adds to the other voices
    {
        // every voice comes from the same tones, so the filters' phase decides whether two tabs add
        // or cancel. With 2-pole flute groups (the same RC filters as the reeds) adding Flute 8'
        // must make a registration louder, never quieter (it was 1-2 dB quieter with 4 poles).
        auto level = [] (std::initializer_list<int> voices)
        {
            Engine e; e.prepare (SR); Settings st; for (int v : voices) st.voice[v] = 1.0f; e.setSettings (st);
            for (int k : { 12, 16, 19, 31, 36, 40, 43 }) e.noteOn (Engine::kUpper, k);
            std::vector<float> x ((size_t) (1.5 * SR)); e.render (x.data(), (int) x.size());
            double a = 0; for (size_t i = (size_t) (0.5 * SR); i < x.size(); ++i) a += (double) x[i] * x[i];
            return 10.0 * std::log10 (a / (double) (x.size() - (size_t) (0.5 * SR)));
        };
        for (int v : { 6, 8, 9, 10 }) // String, Trumpet, Saxophone, Oboe 8'
        {
            const double alone = level ({ v }), withFlute = level ({ v, 5 });
            std::printf ("info: Swell voice %d alone %.1f dB, with Flute 8' %.1f dB\n", v, alone, withFlute);
            CHECK (withFlute > alone + 0.5, "adding Flute 8' makes Swell voice %d louder (%+.1f dB)", v, withFlute - alone);
        }
    }

    // ------------------------------------------------ switches that change a gain while notes sound
    // The volume tabs, Pedal Volume, the pedal tabs and the master (automation, a MIDI knob) must not
    // click: the peak of the second difference right after the switch stays below the steady one.
    {
        auto d2peak = [] (const std::vector<float>& x, size_t a, size_t b)
        { double m = 0; for (size_t i = std::max<size_t> (a, 2); i < b && i < x.size(); ++i) m = std::max (m, (double) std::fabs (x[i] - 2 * x[i - 1] + x[i - 2])); return m; };
        struct Sw { const char* name; void (*f) (Settings&); };
        const Sw sws[] = {
            { "Master 0.7 -> 0.35", [] (Settings& s) { s.master = 0.35f; } },
            { "Swell Vol Full -> Soft", [] (Settings& s) { s.swellVolFull = false; } },
            { "Great Vol Full -> Soft", [] (Settings& s) { s.greatVolFull = false; } },
            { "Organ Vol Solo -> Ens.", [] (Settings& s) { s.organVolSolo = false; } },
            { "Pedal Volume Med -> Full", [] (Settings& s) { s.pedLevel = 2; } },
            { "Pedal Bourdon off (the only pedal tab)", [] (Settings& s) { s.pedBourdon = false; } },
        };
        for (const auto& sw : sws)
        {
            Engine e; e.prepare (SR);
            Settings s; s.voice[1] = s.voice[5] = s.voice[12] = 1.0f; s.voice[kVoiceGreatBase + 1] = 1.0f; s.pedBourdon = true;
            e.setSettings (s); e.setExpression (1.0f);
            for (int k : { 12, 16, 19, 24 }) e.noteOn (Engine::kUpper, k);
            for (int k : { 0, 4, 7 }) e.noteOn (Engine::kLower, k);
            e.noteOn (Engine::kPedal, 0);
            std::vector<float> x ((size_t) SR);
            const size_t at = (size_t) (0.7 * SR) + 37;
            e.render (x.data(), (int) at);
            sw.f (s); e.setSettings (s);
            e.render (x.data() + at, (int) (x.size() - at));
            const double ratio = d2peak (x, at, at + 96) / d2peak (x, at - (size_t) (0.3 * SR), at);
            CHECK (ratio < 1.0, "%s while playing: no click (step %.2fx the steady peak)", sw.name, ratio);
        }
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
        // the quickest of three: a shared CI computer that stalls for half a second is not the engine's cost
        float peak = 0;
        double all = 1.0e9;
        for (int pass = 0; pass < 3; ++pass)
        {
            auto t2 = std::chrono::high_resolution_clock::now();
            for (int i = 0; i < 375; ++i) { e.render (buf.data(), 256); for (float x : buf) peak = std::max (peak, std::fabs (x)); }
            auto t3 = std::chrono::high_resolution_clock::now();
            all = std::min (all, std::chrono::duration<double> (t3 - t2).count());
        }
        const double one = std::chrono::duration<double> (t1 - t0).count();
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

    // ---------------------------------------------------------------- power amp (7591 push-pull)
    {
        std::printf ("\n-- power amp\n");
        tube::PowerAmp a; a.prepare (SR);
        CHECK (std::abs (a.curve (0.01f) - 0.01f) < 1e-5f && std::abs (a.curve (0.2f) - 0.2f) < 0.002f, "unity gain for small signals (0.2 -> %.4f)", a.curve (0.2f));
        CHECK (std::abs (a.curve (5.0f) - 1.0f / 1.3f) < 1e-4f && std::abs (a.curve (-5.0f) + 1.0f / 1.3f) < 1e-4f, "ceiling %.4f, symmetric (push-pull)", a.curve (5.0f));
        auto h3 = [&] (float amp)
        {
            double c1 = 0, s1 = 0, c3 = 0, s3 = 0; const int N = 4800;
            for (int i = 0; i < N; ++i)
            {
                const double ph = 2 * 3.14159265358979 * 10 * i / N; const float y = a.curve (amp * (float) std::sin (ph));
                c1 += y * std::cos (ph); s1 += y * std::sin (ph); c3 += y * std::cos (3 * ph); s3 += y * std::sin (3 * ph);
            }
            return 20 * std::log10 (std::hypot (c3, s3) / std::hypot (c1, s1));
        };
        CHECK (h3 (0.5f) < -45.0 && h3 (0.7f) < -35.0 && h3 (1.2f) > -20.0, "feedback: 3rd harmonic %.0f dB at 0.5, %.0f dB at 0.7, %.0f dB clipping at 1.2", h3 (0.5f), h3 (0.7f), h3 (1.2f));
        // supply sag: a long loud passage lowers the ceiling, and it comes back
        // (at 1 kHz: a low note's flat tops are tilted by the output transformer's high-pass)
        a.reset();
        float pk = 0;
        for (int i = 0; i < (int) SR; ++i) { const float y = a.process (3.0f * (float) std::sin (2 * 3.14159265358979 * 1000.0 * i / SR)); if (i > (int) SR / 2) pk = std::max (pk, y); }
        CHECK (pk < 0.97f / 1.3f && pk > 0.88f / 1.3f, "sag: ceiling under full load %.3f (idle %.3f)", pk, 1.0f / 1.3f);
        // the loop's frequency response (2026-12-09): flat for a small signal, but the feedback is weaker
        // in the deep bass and the treble, so there the same level has more harmonics
        auto tone = [&] (double f, float amp, double& h3)
        {
            tube::PowerAmp p; p.prepare (SR, 4); const int N = (int) SR;
            double c1 = 0, s1 = 0, c3 = 0, s3 = 0;
            for (int i = 0; i < N; ++i)
            {
                const double ph = 2 * 3.14159265358979 * f * i / SR; const float y = p.process (amp * (float) std::sin (ph));
                if (i >= N / 2) { c1 += y * std::cos (ph); s1 += y * std::sin (ph); c3 += y * std::cos (3 * ph); s3 += y * std::sin (3 * ph); }
            }
            h3 = 20 * std::log10 (std::hypot (c3, s3) / std::hypot (c1, s1));
            return 20 * std::log10 (2 * std::hypot (c1, s1) / (N / 2) / amp);
        };
        double hx, hBass, hMid, hTreble;
        const double g33 = tone (33, 0.05f, hx), g1k = tone (1000, 0.05f, hx), g10k = tone (10000, 0.05f, hx);
        tone (33, 0.7f, hBass); tone (1000, 0.7f, hMid); tone (6000, 0.7f, hTreble);
        CHECK (std::abs (g1k) < 0.1 && std::abs (g33) < 0.5 && std::abs (g10k) < 0.5, "small signal flat: %+.2f dB at 33 Hz, %+.2f at 1 kHz, %+.2f at 10 kHz", g33, g1k, g10k);
        CHECK (hBass > hMid + 6 && hTreble > hMid + 6, "3rd harmonic at 0.7: %.0f dB at 33 Hz, %.0f at 1 kHz, %.0f at 6 kHz", hBass, hMid, hTreble);
        // the loop's equation, g + k * pair (g) = q, solved for any jump from one sample to the next (2026-12-23: the
        // earlier solver gave up after 12 steps, and a hard-driven full organ had wrong samples)
        std::mt19937 rng (7); std::uniform_real_distribution<float> uni (-1.0f, 1.0f);
        {
            const auto& m = tube::PowerAmp::model();
            tube::PowerAmp::Stage st; st.model = &m;
            double worst = 0;
            for (int i = 0; i < 200000; ++i)
            {
                const float sc = 0.96f + 0.04f * uni (rng), k = m.A * (0.5f + 0.5f * std::abs (uni (rng))), q = uni (rng) * (i % 3 == 0 ? 40.0f : i % 3 == 1 ? 8.0f : 0.1f);
                const double p = st.solve (q, k, sc), g = (double) q - (double) k * p;             // the grid that p implies
                const double u = std::min (std::abs (g) / sc * m.gScale, (double) m.st.size() - 1.001);
                const size_t j = (size_t) u; const double pair = std::copysign (sc * (m.st[j] + (m.st[j + 1] - m.st[j]) * (u - (double) j)), g);
                worst = std::max (worst, std::abs (pair - p));
            }
            CHECK (worst < 1.0e-4, "feedback loop solved at every sample (worst error %.1e of %.2f)", worst, m.stMax);
        }
    }

    // ---------------------------------------------------------------- pre-amp tubes: same headroom
    {
        std::printf ("\n-- pre-amp tubes\n");
        const auto* m = tube::triodeModels();
        auto through = [] (const tube::TriodeModel& t)
        {
            return [&t] (double u)
            {
                if (t.table == nullptr) return (double) (tube::ManualPreamp::curve ((float) u * t.gain, t) / t.gain);
                return (double) ((*t.table) ((float) u * t.inScale) * t.outScale);
            };
        };
        const double ref = tube::headroomOf (through (m[0]));
        CHECK (std::abs (ref - 1.554) < 0.01, "12AX7 (unchanged) reaches 10%% THD at %.3f", ref);
        double worst = 0; const char* worstName = "";
        for (int i = 1; i < tube::kNumTriodes; ++i)
        {
            const double dB = std::abs (20.0 * std::log10 (tube::headroomOf (through (m[i])) / ref));
            if (dB > worst) { worst = dB; worstName = m[i].name; }
        }
        CHECK (worst < 0.1, "the other pre-amp tube reaches 10%% THD at the 12AX7's level (worst %s, %.3f dB off)", worstName, worst);
        // each keeps its own curve: cleaner than the 12AX7 well below that level
        bool cleaner = true;
        for (int i = 1; i < tube::kNumTriodes; ++i) cleaner = cleaner && tube::sineThd (through (m[i]), 0.5) < 0.5 * tube::sineThd (through (m[0]), 0.5);
        CHECK (cleaner, "below it the 300B stays cleaner than the 12AX7 (its own curve)");
    }

    // ---------------------------------------------------------------- power amp drive
    {
        std::printf ("\n-- power amp drive\n");
        auto render = [] (float driveDb)
        {
            Engine e; e.prepare (SR); Settings s;
            s.voice[kVoiceSwellBase + 5] = 1; s.voice[kVoiceSwellBase + 6] = 1; s.voice[kVoiceGreatBase + 1] = 1;
            s.brillianceFull = true; s.driveDb = driveDb; s.master = 1.0f;
            e.setSettings (s); e.reset();
            for (int k : { 28, 32, 35, 40 }) e.noteOn (0, k);
            for (int k : { 16, 19 }) e.noteOn (1, k);
            std::vector<float> y ((size_t) SR); e.render (y.data(), (int) y.size());
            return y;
        };
        auto crest = [] (const std::vector<float>& y)
        {
            double a = 0; float pk = 0;
            for (size_t i = y.size() / 2; i < y.size(); ++i) { a += (double) y[i] * y[i]; pk = std::max (pk, std::abs (y[i])); }
            return 20.0 * std::log10 (pk / std::sqrt (a / (double) (y.size() / 2)));
        };
        const auto d0 = render (0), d18 = render (18);
        CHECK (crest (d18) < crest (d0) - 1.0, "Drive +18 dB flattens the peaks: crest %.1f dB -> %.1f dB", crest (d0), crest (d18));
        // pre-amp tubes left (owner, 2026-12-24): the 12AX7 and the 300B; the removed ones, saved in
        // old presets or projects, open as the 300B
        {
            using tube::TubeAmp;
            CHECK (TubeAmp::numPreampTubes() == 2 && TubeAmp::preampTubeIndex ("12AX7") == 0 && TubeAmp::preampTubeIndex ("300B") == 1, "pre-amp tubes: 12AX7, 300B");
            bool closest = true;
            for (auto* n : { "12AT7", "6SN7", "5751", "12AY7", "12AU7" }) closest = closest && TubeAmp::preampTubeIndex (n) == 1;
            CHECK (closest && TubeAmp::preampTubeIndex ("nope") == -1, "removed pre-amp tubes (12AT7, 6SN7, 5751, 12AY7, 12AU7) load as the 300B");
        }
        // changing the oversampling while it plays crossfades: no click. Off (1x) has sharper
        // steps of its own, so the yardstick is the largest step of any setting playing steadily.
        {
            auto make = [] (Engine& e, int f)
            {
                Settings s;
                s.voice[kVoiceSwellBase + 5] = 1; s.voice[kVoiceSwellBase + 6] = 1; s.voice[kVoiceGreatBase + 1] = 1;
                s.brillianceFull = true; s.driveDb = 12.0f; s.master = 1.0f;
                e.setAmpOversampling (f); e.prepare (SR); e.setSettings (s); e.reset();
                for (int k : { 28, 32, 35, 40 }) e.noteOn (0, k);
            };
            std::vector<float> y ((size_t) (0.1 * SR));
            float steady = 0, switching = 0;
            for (int f : { 1, 2, 4, 8, 16 })
            {
                Engine e; make (e, f);
                e.render (y.data(), (int) y.size());
                for (int rep = 0; rep < 8; ++rep)   // as long as the switching run below
                {
                    const float last = y.back();
                    e.render (y.data(), (int) y.size());
                    steady = std::max (steady, std::abs (y[0] - last));
                    for (size_t i = 1; i < y.size(); ++i) steady = std::max (steady, std::abs (y[i] - y[i - 1]));
                }
            }
            Engine e; make (e, 4);
            e.render (y.data(), (int) y.size());
            float prev = y.back();
            for (int f : { 16, 1, 8, 2, 4, 1, 4 })
            {
                e.setAmpOversampling (f);
                e.render (y.data(), (int) y.size());
                for (float v : y) { switching = std::max (switching, std::abs (v - prev)); prev = v; }
            }
            CHECK (switching <= steady * 1.02f, "oversampling switch without a click: largest step %.4f (steady, any setting %.4f)", switching, steady);
            // changing the pre-amps' tube crossfades the same way. A steady low tone has only small steps, so a
            // switch at its crest, where the two tubes are furthest apart (0.24), would stand out
            auto largest = [] (int from, bool switching)
            {
                tube::TubeAmp t; t.setOversampling (4); t.setDriveDb (12.0f); t.setPreampTube (from); t.prepare (SR);
                float prev = 0, most = 0;
                for (int i = 0; i < 48000; ++i)
                {
                    if (switching && i % 4800 == 60) t.setPreampTube (1 - t.preampTube());
                    float u = 0.5f * (float) std::sin (2 * 3.14159265358979 * 200.0 * i / SR), l = 0;
                    t.manuals (u, l);
                    const float v = t.power (u);
                    if (i > 480) most = std::max (most, std::abs (v - prev));
                    prev = v;
                }
                return most;
            };
            const float still = std::max (largest (0, false), largest (1, false)), changing = largest (0, true);
            CHECK (changing <= still * 1.5f, "tube switch without a click: largest step %.4f (steady, either tube %.4f)", changing, still);
        }
    }

    // ---------------------------------------------------------------- built-in rotating speaker
    {
        std::printf ("\n-- built-in Leslie (Leslie Trem, Leslie Int./Ext.)\n");
        auto sine = [] (double hz, double sec, float amp)
        {
            std::vector<float> x ((size_t) (sec * SR));
            for (size_t i = 0; i < x.size(); ++i) x[i] = amp * (float) std::sin (2.0 * 3.14159265358979 * hz * (double) i / SR);
            return x;
        };
        auto run = [] (leslie::LeslieEngine& rs, const std::vector<float>& x, std::vector<float>& l, std::vector<float>& r)
        {
            l.assign (x.size(), 0.0f); r.assign (x.size(), 0.0f);
            rs.process (x.data(), l.data(), r.data(), (int) x.size());
        };
        // level envelope in 5 ms windows, from 'from' seconds on
        auto envelope = [] (const std::vector<float>& y, double from)
        {
            std::vector<float> env;
            const size_t w = (size_t) (0.005 * SR);
            for (size_t i = (size_t) (from * SR); i + w <= y.size(); i += w)
            {
                double a = 0; for (size_t k = 0; k < w; ++k) a += (double) y[i + k] * y[i + k];
                env.push_back ((float) std::sqrt (a / (double) w));
            }
            return env;
        };
        auto modRate = [] (const std::vector<float>& env, double want)   // envelope period by autocorrelation
        {
            double m = 0; for (float v : env) m += v; m /= (double) env.size();
            const int lo = (int) (0.6 / want / 0.005), hi = (int) (1.4 / want / 0.005);
            int best = lo; double bestC = -1e30;
            for (int lag = lo; lag <= hi; ++lag)
            {
                double c = 0; int n = 0;
                for (size_t i = 0; i + (size_t) lag < env.size(); ++i, ++n) c += (env[i] - m) * (env[i + (size_t) lag] - m);
                c /= std::max (1, n);
                if (c > bestC) { bestC = c; best = lag; }
            }
            return 1.0 / (best * 0.005);
        };
        auto depthDb = [] (const std::vector<float>& env)
        {
            float lo = 1e9f, hi = 0; for (float v : env) { lo = std::min (lo, v); hi = std::max (hi, v); }
            return 20.0 * std::log10 (hi / std::max (lo, 1e-9f));
        };

        leslie::LeslieEngine rs; std::vector<float> l, r;

        // External: the output is the organ's own output, sample for sample
        rs.setInternal (false); rs.setFast (true); rs.prepare (SR);
        auto x = sine (523.25, 1.0, 0.5f);
        run (rs, x, l, r);
        bool same = true; for (size_t i = 0; i < x.size(); ++i) same = same && l[i] == x[i] && r[i] == x[i];
        CHECK (same, "External: left and right are the dry output, bit for bit");

        // Internal, slow (chorus) and fast (tremolo): the treble swirls at the rotor speed
        for (bool fast : { false, true })
        {
            rs.setInternal (true); rs.setFast (fast); rs.prepare (SR);
            x = sine (3000.0, fast ? 3.0 : 9.0, 0.3f);
            run (rs, x, l, r);
            const auto env = envelope (l, 1.0);
            const double want = fast ? leslie::LeslieEngine::kFastHz : leslie::LeslieEngine::kSlowHz;
            const double rate = modRate (env, want);
            CHECK (std::abs (rate - want) < want * 0.08, "%s: 3 kHz swirls at %.2f Hz (rotor %.2f Hz)", fast ? "Fast" : "Slow", rate, want);
            // a pure sine through several paths of the console dips deep where they cancel
            CHECK (depthDb (env) > 6.0 && depthDb (env) < 60.0, "%s: 3 kHz level swing %.1f dB", fast ? "Fast" : "Slow", depthDb (env));
        }

        // the bass stays on the still woofer
        rs.setInternal (true); rs.setFast (true); rs.prepare (SR);
        x = sine (80.0, 3.0, 0.3f);
        run (rs, x, l, r);
        {
            std::vector<float> env;
            const size_t w = (size_t) (SR / 80.0) * 2;
            for (size_t i = (size_t) SR; i + w <= l.size(); i += w)
            { double a = 0; for (size_t k = 0; k < w; ++k) a += (double) l[i + k] * l[i + k]; env.push_back ((float) std::sqrt (a / (double) w)); }
            // the first-order series crossover (DSO Dwg. 7B) leaves a little bass on the rotor
            CHECK (depthDb (env) < 1.0, "80 Hz on the woofer: level swing %.2f dB", depthDb (env));
        }

        // the speakers' own curves (Jensen C8R on the rotor, 12" woofer): level of steady sines,
        // averaged over many turns of the fast rotor, against the dry level
        {
            int voicing = leslie::Speakers::Festival;   // the curves until 0.8.4 (Lucy below)
            auto levelDb = [&] (double hz)
            {
                rs.setInternal (true); rs.setFast (true); rs.setSpeakerVoicing (voicing); rs.prepare (SR);
                auto s0 = sine (hz, 3.0, 0.2f); run (rs, s0, l, r);
                double a = 0, b = 0;
                for (size_t i = (size_t) SR; i < s0.size(); ++i) { a += (double) s0[i] * s0[i]; b += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]); }
                return 10.0 * std::log10 (b / a);
            };
            const double d33 = levelDb (32.7), d90 = levelDb (90), d250 = levelDb (250), d1k = levelDb (1000), d3k = levelDb (3000), d12k = levelDb (12000);
            std::printf ("      speaker curve: 33 Hz %+.1f  90 Hz %+.1f  250 Hz %+.1f  1 kHz %+.1f  3 kHz %+.1f  12 kHz %+.1f dB\n", d33, d90, d250, d1k, d3k, d12k);
            CHECK (d33 < -10.0 && d33 > -24.0, "10\" stationary, open back: pedal C 32.7 Hz at %+.1f dB", d33);
            CHECK (d90 > -1.5 && d90 < 4.0, "10\" resonance near 100 Hz holds up 90 Hz: %+.1f dB", d90);
            // through the drum the bright beam reaches a microphone only part of each turn, so on
            // average, and through the foam drum, the treble sits a few dB under the mids (dark, as
            // the owner asked), without losing it (and the drum cavity lifts ~700 Hz)
            CHECK (d3k < d1k - 3.0 && d3k > d1k - 10.0, "drum: 3 kHz %.1f dB under 1 kHz, averaged over the turn", d1k - d3k);
            CHECK (d12k < -15.0, "C8R top: 12 kHz at %+.1f dB", d12k);
            CHECK (std::abs (d250) < 3.0, "woofer mid-bass: 250 Hz at %+.1f dB", d250);

            // a choice since 2026-12-11, Lucy (refit to the record the same day): a strong resonance
            // over the mids, little bass (the rotor cut under 250 Hz, the 10" 12 dB down), a steep top
            voicing = leslie::Speakers::Lucy;
            const double e33 = levelDb (32.7), e90 = levelDb (90), e250 = levelDb (250), e1k = levelDb (1000), e3k = levelDb (3000), e12k = levelDb (12000);
            rs.setSpeakerVoicing (leslie::Speakers::Lucy);
            std::printf ("      Lucy curve:    33 Hz %+.1f  90 Hz %+.1f  250 Hz %+.1f  1 kHz %+.1f  3 kHz %+.1f  12 kHz %+.1f dB\n", e33, e90, e250, e1k, e3k, e12k);
            CHECK (e33 < -12.0, "Lucy: pedal C 32.7 Hz at %+.1f dB", e33);
            CHECK (e90 > -26.0 && e90 < -12.0, "Lucy: little bass, 90 Hz at %+.1f dB", e90);
            CHECK (e3k > e1k + 10.0 && e3k < e1k + 20.0, "Lucy: 3 kHz %+.1f dB over 1 kHz (the resonance through the window)", e3k - e1k);
            CHECK (e12k < -15.0, "Lucy: C8R top, 12 kHz at %+.1f dB", e12k);
            CHECK (e250 > -26.0 && e250 < -12.0, "Lucy: little bass, 250 Hz at %+.1f dB", e250);
            CHECK (e3k > e250 + 20.0, "Lucy: 3 kHz %+.1f dB over 250 Hz (the record's harmonics over its fundamentals)", e3k - e250);
        }

        // Doppler on the fast rotor: the pitch of 3 kHz moves about +-30 cents on the direct path;
        // the walls' paths, each with its own Doppler, push the sum's momentary pitch a little further
        {
            double maxC = 0, minC = 0;
            const size_t from = (size_t) SR;
            std::vector<double> zc;
            x = sine (3000.0, 3.0, 0.3f); run (rs, x, l, r);
            for (size_t i = from + 1; i < l.size(); ++i)
                if (l[i - 1] < 0 && l[i] >= 0) zc.push_back ((double) (i - 1) + (-l[i - 1]) / (l[i] - l[i - 1]));
            const size_t span = 30; // periods per estimate (10 ms)
            for (size_t k = span; k < zc.size(); k += 5)
            {
                const double f = span * SR / (zc[k] - zc[k - span]);
                const double c = 1200.0 * std::log2 (f / 3000.0);
                maxC = std::max (maxC, c); minC = std::min (minC, c);
            }
            CHECK (maxC > 8 && maxC < 60 && minC < -8 && minC > -60, "Fast: Doppler swing %+.0f / %+.0f cents", maxC, minC);
        }

        // run-up and run-down between the two motors
        {
            rs.setInternal (true); rs.setFast (false); rs.prepare (SR);
            std::vector<float> z ((size_t) SR / 100, 0.0f), zl (z.size()), zr (z.size());
            rs.setFast (true);
            double t90 = -1;
            for (int b = 0; b < 1500 && t90 < 0; ++b)
            {
                rs.process (z.data(), zl.data(), zr.data(), (int) z.size());
                if (rs.rotorHz() >= leslie::LeslieEngine::kSlowHz + 0.9 * (leslie::LeslieEngine::kFastHz - leslie::LeslieEngine::kSlowHz)) t90 = (b + 1) * 0.01;
            }
            CHECK (t90 > 0.8 && t90 < 1.5, "Slow -> Fast: 90%% of the fast speed after %.2f s (settles in ~1.5 s)", t90);
            rs.setFast (false);
            double t90d = -1;
            for (int b = 0; b < 1500 && t90d < 0; ++b)
            {
                rs.process (z.data(), zl.data(), zr.data(), (int) z.size());
                if (rs.rotorHz() <= leslie::LeslieEngine::kFastHz - 0.9 * (leslie::LeslieEngine::kFastHz - leslie::LeslieEngine::kSlowHz)) t90d = (b + 1) * 0.01;
            }
            CHECK (t90d > t90 && t90d < 7.5, "Fast -> Slow: 90%% of the way down after %.2f s", t90d);
        }

        // STOP (2026-12-11): from fast and from slow the drum coasts and comes to rest facing the
        // grille, smoothly (no jump in angle or speed), and a motor takes it up again
        {
            using LE = leslie::LeslieEngine;
            std::vector<float> z ((size_t) SR / 100, 0.0f), zl (z.size()), zr (z.size());
            for (int from = 0; from < 2; ++from)
            {
                rs.setInternal (true); rs.setSpeed (from == 0 ? LE::Fast : LE::Slow); rs.prepare (SR);
                for (int b = 0; b < 37; ++b) rs.process (z.data(), zl.data(), zr.data(), (int) z.size());   // somewhere in a turn
                rs.setSpeed (LE::Stop);
                double tStop = -1, maxRise = 0, prev = rs.rotorHz();
                for (int b = 0; b < 2000 && tStop < 0; ++b)
                {
                    for (size_t i = 0; i < z.size(); i += 48)
                        rs.process (z.data(), zl.data(), zr.data(), 48);
                    maxRise = std::max (maxRise, rs.rotorHz() - prev);
                    prev = rs.rotorHz();
                    if (rs.rotorHz() == 0.0) tStop = (b + 1) * 0.01;
                }
                const double a = rs.rotorAngle();
                CHECK (tStop > (from == 0 ? 5.0 : 0.5) && tStop < (from == 0 ? 10.0 : 4.0) && maxRise <= 1.0e-9 && (a < 1.0e-6 || a > 2.0 * 3.14159265 - 1.0e-6),
                       "%s -> Stop: at rest after %.2f s, angle %.6f rad (facing the grille), never speeds up on the way", from == 0 ? "Fast" : "Slow", tStop, a);
            }
            // at rest: a steady sine comes out steady (no rotation left)
            x = sine (1000.0, 1.0, 0.5f);
            std::vector<float> a (x.size()), b (x.size());
            rs.process (x.data(), a.data(), b.data(), (int) x.size());
            float lo = 1e9f, hi = 0;
            for (size_t i = (size_t) (0.5 * SR); i + 48 < x.size(); i += 48)
            {
                float pk = 0; for (size_t j = i; j < i + 48; ++j) pk = std::max (pk, std::abs (a[j]));
                lo = std::min (lo, pk); hi = std::max (hi, pk);
            }
            CHECK (hi - lo < 0.01f * hi, "Stop: still drum, steady 1 kHz (%.4f .. %.4f)", lo, hi);
            rs.setSpeed (LE::Slow);
            for (int b = 0; b < 300; ++b) rs.process (z.data(), zl.data(), zr.data(), (int) z.size());
            CHECK (std::abs (rs.rotorHz() - LE::kSlowHz) < 0.01, "Stop -> Slow: back to %.3f Hz", rs.rotorHz());
            rs.setSpeed (LE::Stop); rs.prepare (SR);
            CHECK (rs.rotorHz() == 0.0 && rs.rotorAngle() == 0.0, "prepared on Stop: at rest facing the grille");
        }

        // overall level: noise through the speaker comes out at about the dry level
        {
            rs.setInternal (true); rs.setFast (false); rs.prepare (SR);
            std::vector<float> n ((size_t) (4.0 * SR));
            uint32_t seed = 1;
            float z = 0; // noise darkened above 1 kHz, about the spectrum of a full registration
            for (auto& v : n) { seed = seed * 1664525u + 1013904223u; z += 0.123f * (0.6f * ((float) (seed >> 8) / 8388608.0f - 1.0f) - z); v = z; }
            run (rs, n, l, r);
            double a = 0, b = 0, c = 0;
            for (size_t i = (size_t) SR; i < n.size(); ++i) { a += (double) n[i] * n[i]; b += (double) l[i] * l[i]; c += (double) r[i] * r[i]; }
            const double dl = 10 * std::log10 (b / a), dr = 10 * std::log10 (c / a);
            CHECK (std::abs (dl) < 1.5 && std::abs (dr) < 1.5, "organ-like noise level through the speaker: L %+.2f dB, R %+.2f dB", dl, dr);
        }

        // the Lucy speaker voicing: about the same level, brighter at 2-5 kHz, and switching it
        // while playing does not click; Festival ("Jensen legacy") is the default (owner, 2026-12-11)
        {
            CHECK (leslie::LeslieEngine().speakerVoicing() == leslie::Speakers::Festival, "Festival (Jensen legacy) speaker voicing is the default");
            std::vector<float> n ((size_t) (4.0 * SR));
            uint32_t seed = 1;
            float z = 0;
            for (auto& v : n) { seed = seed * 1664525u + 1013904223u; z += 0.123f * (0.6f * ((float) (seed >> 8) / 8388608.0f - 1.0f) - z); v = z; }
            leslie::LeslieEngine lu; lu.setInternal (true); lu.setFast (false); lu.setSpeakerVoicing (leslie::Speakers::Lucy); lu.prepare (SR);
            run (lu, n, l, r);
            double a = 0, b = 0;
            for (size_t i = (size_t) SR; i < n.size(); ++i) { a += (double) n[i] * n[i]; b += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]); }
            const double d = 10 * std::log10 (b / a);
            CHECK (std::abs (d) < 1.5, "Lucy voicing: organ-like noise level through the speaker %+.2f dB", d);
            // 3 kHz tone: louder through Lucy than through Festival
            auto t3 = sine (3000.0, 2.0, 0.2f);
            auto level = [&] (int v)
            {
                leslie::LeslieEngine e2; e2.setInternal (true); e2.setFast (false); e2.setSpeakerVoicing (v); e2.prepare (SR);
                std::vector<float> l2, r2; run (e2, t3, l2, r2);
                double s2 = 0; for (size_t i = (size_t) (0.5 * SR); i < l2.size(); ++i) s2 += (double) l2[i] * l2[i];
                return 10 * std::log10 (s2);
            };
            const double up = level (leslie::Speakers::Lucy) - level (leslie::Speakers::Festival);
            CHECK (up > 6.0, "Lucy voicing: 3 kHz is %+.1f dB against Festival (cone presence, no foam drum)", up);
            // switch voicing in the middle of a tone: no step bigger than the tone's own
            auto t1 = sine (1000.0, 0.5, 0.3f);
            leslie::LeslieEngine sw; sw.setInternal (true); sw.setFast (false); sw.setSpeakerVoicing (leslie::Speakers::Festival); sw.prepare (SR);
            std::vector<float> a1 (t1.size()), b1 (t1.size());
            sw.process (t1.data(), a1.data(), b1.data(), 12000);
            sw.setSpeakerVoicing (leslie::Speakers::Lucy);
            sw.process (t1.data() + 12000, a1.data() + 12000, b1.data() + 12000, (int) t1.size() - 12000);
            float jump = 0; for (size_t i = 11000; i < 13000; ++i) jump = std::max (jump, std::abs (a1[i] - a1[i - 1]));
            float own = 0; for (size_t i = 6000; i < 11000; ++i) own = std::max (own, std::abs (a1[i] - a1[i - 1]));
            CHECK (jump < 1.6f * own, "switching speaker voicing while playing: largest step %.4f (tone's own %.4f)", jump, own);
        }

        // the extra 8" drivers (2026-12-12): each keeps the legacy drum and swaps only the
        // cone, so it sits close to Jensen legacy (within a few dB everywhere), at the same level
        // on organ-like noise, with its own name, and switching to it while playing does not click
        {
            using SP = leslie::Speakers;
            std::vector<float> n ((size_t) (4.0 * SR));
            uint32_t seed = 1;
            float z = 0;
            for (auto& v : n) { seed = seed * 1664525u + 1013904223u; z += 0.123f * (0.6f * ((float) (seed >> 8) / 8388608.0f - 1.0f) - z); v = z; }
            auto noiseDb = [&] (int v)
            {
                leslie::LeslieEngine e2; e2.setInternal (true); e2.setFast (false); e2.setSpeakerVoicing (v); e2.prepare (SR);
                run (e2, n, l, r);
                double a = 0, b = 0;
                for (size_t i = (size_t) SR; i < n.size(); ++i) { a += (double) n[i] * n[i]; b += 0.5 * ((double) l[i] * l[i] + (double) r[i] * r[i]); }
                return 10 * std::log10 (b / a);
            };
            auto toneDb = [&] (int v, double hz)
            {
                leslie::LeslieEngine e2; e2.setInternal (true); e2.setSpeed (leslie::LeslieEngine::Stop); e2.setSpeakerVoicing (v); e2.prepare (SR);
                auto t = sine (hz, 1.0, 0.2f); run (e2, t, l, r);
                double s2 = 0; for (size_t i = (size_t) (0.5 * SR); i < l.size(); ++i) s2 += (double) l[i] * l[i];
                return 10 * std::log10 (s2);
            };
            const double ref = noiseDb (SP::Festival);
            for (int v = SP::JensenIdeal; v < SP::kNumVoicings; ++v)
            {
                const auto* d = SP::driver (v);
                CHECK (d != nullptr && std::abs (noiseDb (v) - ref) < 0.5, "%s: organ-like noise level %+.2f dB against Jensen legacy", d->name, noiseDb (v) - ref);
                double worst = 0;
                for (double hz : { 300.0, 700.0, 1500.0, 3000.0, 6000.0 }) worst = std::max (worst, std::abs (toneDb (v, hz) - toneDb (SP::Festival, hz)));
                // the measured Jensens differ from the legacy model by up to ~8 dB; the Rotosonic is not another cone
                // but another drum, whose slot stopped where it faces a microphone is brighter than the Festival's baffle
                // (so is the foam rotor computed from its shape, since 2026-12-30: the impulse responses' drum)
                const bool drum = v == SP::Unit14L || v == SP::Unit102 || SP::usesIR (v);
                const double allowed = drum ? 18.0 : 12.0;
                CHECK (worst < allowed, "%s: within %.1f dB of Jensen legacy from 300 Hz to 6 kHz (%s)", d->name, worst, drum ? "another drum" : "same drum, other cone");
                for (int w = 0; w < v; ++w)
                    if (w >= SP::JensenIdeal) CHECK (std::string (SP::driver (w)->name) != d->name, "%s: its own name", d->name);
            }
            CHECK (SP::driver (SP::Festival) == nullptr && SP::driver (SP::Lucy) == nullptr && SP::driver (SP::kNumVoicings) == nullptr, "legacy and Lucy are not modelled drivers");
            CHECK (SP::clampVoicing (99) == SP::Festival && SP::clampVoicing (-1) == SP::Festival, "unknown speaker number: Jensen legacy");
            CHECK (toneDb (SP::RadioPA50s, 6000.0) < toneDb (SP::Festival, 6000.0) - 3.0
                   && toneDb (SP::RadioPA50s, 1200.0) - toneDb (SP::RadioPA50s, 4000.0) > toneDb (SP::Festival, 1200.0) - toneDb (SP::Festival, 4000.0) + 3.0,
                   "Radio/PA 50s: narrow and nasal (6 kHz %+.1f dB against legacy)", toneDb (SP::RadioPA50s, 6000.0) - toneDb (SP::Festival, 6000.0));
            CHECK (toneDb (SP::Altec403A, 6000.0) > toneDb (SP::Festival, 6000.0) + 2.0 && toneDb (SP::JblLE8T, 6000.0) > toneDb (SP::Festival, 6000.0) + 3.0,
                   "Altec 403A and JBL LE8T: wider top (6 kHz %+.1f / %+.1f dB against legacy)",
                   toneDb (SP::Altec403A, 6000.0) - toneDb (SP::Festival, 6000.0), toneDb (SP::JblLE8T, 6000.0) - toneDb (SP::Festival, 6000.0));
            // Jensen ideal and the 17L-2S's 10" are the owner's impulse responses (2026-12-12, 2026-12-30): the zero-latency partitioned
            // convolver gives the same output as a direct convolution, and each IR resampled for
            // 96 kHz has the same response as at 48 kHz
            struct Cone { const char* name; const float* h; int n; double rate; };
            for (auto cone : { Cone { "Jensen ideal", leslie::kJensenIdealIR, leslie::kJensenIdealIRLength, leslie::kJensenIdealIRRate },
                               Cone { "17L-2S", leslie::kLincolnwood10IR, leslie::kLincolnwood10IRLength, leslie::kLincolnwood10IRRate } })
            {
                leslie::Convolver cv; cv.prepare (cone.h, cone.n, cone.rate, 48000.0);
                std::vector<float> xin (12000), yout (12000);
                uint32_t sd = 7;
                for (auto& v : xin) { sd = sd * 1664525u + 1013904223u; v = (float) (sd >> 8) / 8388608.0f - 1.0f; }
                for (size_t k = 0; k < xin.size(); ++k) yout[k] = cv.process (xin[k]);
                double err = 0, big = 0;
                for (size_t k = 0; k < xin.size(); k += 7)
                {
                    double ref = 0;
                    for (int t = 0; t < cone.n && t <= (int) k; ++t) ref += (double) cone.h[t] * xin[k - (size_t) t];
                    err = std::max (err, std::abs (ref - yout[k])); big = std::max (big, std::abs (ref));
                }
                CHECK (err < 1.0e-4 * big, "%s IR: partitioned convolution = direct convolution (max error %.2g of %.2g), no latency", cone.name, err, big);
                auto gainAt = [&] (double sr, double hz)
                {
                    leslie::Convolver c2; c2.prepare (cone.h, cone.n, cone.rate, sr);
                    const int n = (int) sr;
                    double a = 0, b = 0;
                    for (int k = 0; k < n; ++k)
                    {
                        const float in = (float) std::sin (2.0 * 3.14159265358979 * hz * k / sr), o = c2.process (in);
                        if (k > n / 2) { a += (double) in * in; b += (double) o * o; }
                    }
                    return 10 * std::log10 (b / a);
                };
                for (double hz : { 200.0, 1000.0, 3000.0, 6000.0 })
                {
                    const double d96 = gainAt (96000.0, hz) - gainAt (48000.0, hz), d44 = gainAt (44100.0, hz) - gainAt (48000.0, hz);
                    CHECK (std::abs (d96) < 0.5 && std::abs (d44) < 0.5, "%s IR at %.0f Hz: 96 kHz %+.2f dB, 44.1 kHz %+.2f dB against 48 kHz", cone.name, hz, d96, d44);
                }
            }
            // the Rotosonic's drum: turned away it hides the treble far more than the mids, at every rate
            {
                const double pi = 3.14159265358979;
                auto facing = [&] (double rate, double angle, double hz)
                {
                    leslie::Rotosonic d; d.prepare (rate, 0.75, 0.001, { { 0.0, 0.0, 1.0f, 1.0e9 } }, 0.0);
                    double a = 0; float o[2];
                    for (int i = 0; i < (int) (0.2 * rate); ++i)
                    {
                        d.push ((float) std::sin (2.0 * pi * hz * i / rate)); d.process (angle, 0.0, o);
                        if (i >= (int) (0.1 * rate)) a += (double) o[0] * o[0];
                    }
                    return 10 * std::log10 (a / (0.1 * rate) * 2.0);
                };
                const double mid = facing (SR, 0.0, 400.0) - facing (SR, pi, 400.0), high = facing (SR, 0.0, 3200.0) - facing (SR, pi, 3200.0);
                CHECK (mid > 8.0 && mid < 16.0 && high > mid + 10.0, "Rotosonic: facing away 400 Hz loses %.1f dB, 3.2 kHz %.1f dB", mid, high);
                const double sides = facing (SR, 1.0, 1600.0) - facing (SR, -1.0, 1600.0);
                CHECK (std::abs (sides) < 0.01, "Rotosonic: both sides of the drum alike (%+.4f dB)", sides);
                for (double rate : { 44100.0, 96000.0, 192000.0 })
                    for (double at : { 0.0, 1.5, pi })
                    {
                        const double off = facing (rate, at, 1600.0) - facing (SR, at, 1600.0);
                        CHECK (std::abs (off) < 0.3, "Rotosonic at %.0f Hz, slot at %.1f rad: %+.2f dB against 48 kHz", rate, at, off);
                    }
                // turning 6 times a second, the slot's speed (0.178 m of radius) moves the pitch by +-34 cents
                leslie::Rotosonic d; d.prepare (SR, 0.75, 0.001, { { 0.0, 0.0, 1.0f, 1.0e9 } }, 0.0);
                const double w = 2.0 * pi * 6.0 / SR, f = 2.0 * pi * 800.0 / SR, c0 = 0.004;
                double lastPh = 0, top = 0, low = 0;
                std::complex<double> z1, z2, z3;
                float o[2];
                for (int i = 0; i < (int) SR; ++i)
                {
                    const double turned = std::fmod (w * i, 2.0 * pi);
                    d.push ((float) std::sin (f * i)); d.process (turned, w, o);
                    z1 += c0 * ((double) o[0] * std::polar (1.0, -f * i) - z1); z2 += c0 * (z1 - z2); z3 += c0 * (z2 - z3);
                    const double ph = std::arg (z3);
                    const double df = std::remainder (ph - lastPh, 2.0 * pi);
                    lastPh = ph;
                    if (i > (int) (0.3 * SR) && (turned < 1.8 || turned > 4.5))
                    {
                        const double cents = 1200 * std::log2 (1.0 + df / f);
                        top = std::max (top, cents); low = std::min (low, cents);
                    }
                }
                CHECK (top > 22.0 && top < 45.0 && low < -22.0 && low > -45.0, "Rotosonic: Doppler %+.0f / %+.0f cents while the slot is in sight", top, low);
            }
            // the foam rotors of the 10L-2S and the 17L-2S: the lows go round them, the treble hardly does, at every rate; the
            // channel resonates near 400 Hz and passes the treble as it is
            for (auto rotor : { leslie::FoamRotor::eight(), leslie::FoamRotor::ten() })
            {
                const double pi = 3.14159265358979, inches = rotor.diameter / 0.0254;
                auto facing = [&] (double rate, double angle, double hz)
                {
                    leslie::Rotosonic d ({ rotor.radius(), rotor.mouth(), rotor.wall() }); d.prepare (rate, 0.75, 0.001, { { 0.0, 0.0, 1.0f, 1.0e9 } }, 0.0);
                    double a = 0; float o[2];
                    for (int i = 0; i < (int) (0.2 * rate); ++i)
                    {
                        d.push ((float) std::sin (2.0 * pi * hz * i / rate)); d.process (angle, 0.0, o);
                        if (i >= (int) (0.1 * rate)) a += (double) o[0] * o[0];
                    }
                    return 10 * std::log10 (a / (0.1 * rate) * 2.0);
                };
                const double low = facing (SR, 0.0, 250.0) - facing (SR, pi, 250.0), high = facing (SR, 0.0, 3000.0) - facing (SR, pi, 3000.0);
                CHECK (low > 4.0 && low < 13.0 && high > 25.0, "foam rotor of %.0f\": facing away 250 Hz loses %.1f dB, 3 kHz %.1f dB", inches, low, high);
                for (double rate : { 44100.0, 96000.0, 192000.0 })
                    for (double at : { 0.0, 1.0 })
                    {
                        const double off = facing (rate, at, 1600.0) - facing (SR, at, 1600.0);
                        CHECK (std::abs (off) < 0.3, "foam rotor of %.0f\" at %.0f Hz, mouth at %.1f rad: %+.2f dB against 48 kHz", inches, rate, at, off);
                    }
                double top = -99, where = 0;
                for (double hz = 100; hz < 900; hz += 5) { const double db = 20 * std::log10 (std::abs (rotor.channel (hz))); if (db > top) { top = db; where = hz; } }
                const double treble = 20 * std::log10 (std::abs (rotor.channel (6000.0)));
                CHECK (where > 320 && where < 520 && top > 4.0 && top < 11.0 && std::abs (treble) < 1.0, "foam rotor of %.0f\": the channel resonates at %.0f Hz (%+.1f dB), 6 kHz %+.1f dB", inches, where, top, treble);
                // folded into an impulse: the same response
                const float click = 1.0f;
                const auto pipe = rotor.inChannel (&click, 1, SR);
                double worst = 0;
                for (double hz : { 150.0, 400.0, 1000.0, 3000.0, 8000.0 })
                {
                    std::complex<double> s;
                    for (size_t i = 0; i < pipe.size(); ++i) s += (double) pipe[i] * std::polar (1.0, -2.0 * pi * hz * (double) i / SR);
                    worst = std::max (worst, std::abs (20 * std::log10 (std::abs (s) / std::abs (rotor.channel (hz)))));
                }
                CHECK (worst < 0.5, "foam rotor of %.0f\": the channel as an impulse response, within %.2f dB", inches, worst);
            }
            // the Leslies by their labels, the 102 and 103 by the manual (owner, 2026-12-28 and 30): how long each takes to reach within 5 % of the other speed
            {
                struct Times { int voicing; double up, down; };
                for (auto want : { Times { SP::JensenIdeal, 1.5, 7.5 }, Times { SP::Unit17L, 5.0, 7.5 }, Times { SP::Unit14L, 7.0, 7.0 }, Times { SP::Unit102, 15.0, 15.0 } })
                {
                    using LE = leslie::LeslieEngine;
                    LE e2; e2.setInternal (true); e2.setSpeed (LE::Slow); e2.setSpeakerVoicing (want.voicing); e2.prepare (SR);
                    std::vector<float> none (480, 0.0f), a1 (480), b1 (480);
                    auto secondsTo = [&] (int speed)
                    {
                        const double goal = speed == LE::Fast ? LE::kFastHz : LE::kSlowHz;
                        e2.setSpeed (speed);
                        int k = 0;
                        for (; k < 2000 && std::abs (e2.rotorHz() - goal) > 0.05 * (LE::kFastHz - LE::kSlowHz); ++k) e2.process (none.data(), a1.data(), b1.data(), 480);
                        for (int j = 0; j < 2000; ++j) e2.process (none.data(), a1.data(), b1.data(), 480);   // settled for the next
                        return k * 480.0 / SR;
                    };
                    const double up = secondsTo (LE::Fast), down = secondsTo (LE::Slow);
                    CHECK (std::abs (up - want.up) < 0.1 && std::abs (down - want.down) < 0.1, "%s: slow to fast in %.2f s, fast to slow in %.2f s",
                           SP::kUnitNames[SP::unitOf (want.voicing)], up, down);
                }
                // the 17L-2S's 10" is the owner's own impulse response (2026-12-30): darker than the 8" Jensen ideal, and lower
                const double low = toneDb (SP::Unit17L, 60.0) - toneDb (SP::JensenIdeal, 60.0), high = toneDb (SP::Unit17L, 4000.0) - toneDb (SP::JensenIdeal, 4000.0);
                CHECK (low > 0.5 && high < -4.0 && high > -9.0, "17L-2S against the 8\" Jensen ideal: 60 Hz %+.1f dB, 4 kHz %+.1f dB", low, high);
            }
            // the Leslie 102 and 103 (owner, 2026-12-30)
            {
                using LE = leslie::LeslieEngine;
                for (double rate : { 44100.0, 48000.0, 96000.0 })
                {
                    // the Space Generator: with its capacitor turning, one line above the note and almost nothing at or below it
                    for (double hz : { 220.0, 440.0, 1760.0 })
                    {
                        leslie::SpaceGenerator g; g.prepare (rate);
                        constexpr double turns = 5.0;
                        std::complex<double> line[3] {};
                        const int from = (int) rate / 5, to = from + (int) rate;   // one second: whole turns
                        for (int i = 0; i < to; ++i)
                        {
                            const double pi = 3.14159265358979;
                            const double t = i / rate, w = 2.0 * pi * turns * t;
                            const double y = g.process ((float) std::sin (2.0 * pi * hz * t), w, true);
                            if (i >= from) for (int k = 0; k < 3; ++k) line[k] += y * std::polar (2.0 / rate, -2.0 * pi * (hz + (k - 1) * turns) * t);
                        }
                        const double below = 20 * std::log10 (std::abs (line[0])), at = 20 * std::log10 (std::abs (line[1]) + 1e-9), above = 20 * std::log10 (std::abs (line[2]));
                        CHECK (std::abs (above) < 0.5 && at < -50.0 && below < -25.0, "Space Generator, %.0f Hz at %.0f: %+.1f dB sharp, %.0f dB straight, %.0f dB flat", hz, rate, above, at, below);
                    }
                }
                struct Heard { double level = 0, swing = 0; bool finite = true; };
                auto play = [&] (int speed, bool celeste, bool to102, bool to103, bool apart)
                {
                    LE e2; e2.setInternal (true); e2.setSpeed (speed); e2.setSpeakerVoicing (SP::Unit102); e2.setCeleste (celeste); e2.setApart (apart); e2.prepare (SR);
                    auto tone = sine (700.0, 5.0, 0.3f);
                    std::vector<float> none (tone.size(), 0.0f), a1 (tone.size()), b1 (tone.size());
                    e2.process ((to102 ? tone : none).data(), apart ? (to103 ? tone : none).data() : nullptr, a1.data(), b1.data(), (int) tone.size());
                    Heard h; double least = 1e9, most = 0;
                    for (size_t i = (size_t) SR; i + 480 <= a1.size(); i += 480)
                    {
                        double s2 = 0; for (size_t j = i; j < i + 480; ++j) { s2 += (double) a1[j] * a1[j]; h.finite = h.finite && std::isfinite (a1[j]) && std::isfinite (b1[j]); }
                        least = std::min (least, s2); most = std::max (most, s2); h.level += s2;
                    }
                    h.level = 10 * std::log10 (h.level / 400.0 / 480.0 + 1e-20); h.swing = 10 * std::log10 (most / least);
                    return h;
                };
                const auto still = play (LE::Slow, false, true, true, false), celeste = play (LE::Slow, true, true, true, false), stopped = play (LE::Stop, true, true, true, false);
                CHECK (still.swing < 0.1, "102/103, celeste off, Slow: only the speakers that stand still (swing %.2f dB)", still.swing);
                CHECK (celeste.swing > 3.0 && stopped.swing > 2.0, "102/103, celeste on: it beats against the straight sound, Slow %.1f dB, Stop %.1f dB", celeste.swing, stopped.swing);
                const auto trem102 = play (LE::Fast, false, true, false, true), trem103 = play (LE::Fast, false, false, true, true);
                CHECK (trem102.swing > 6.0 && trem103.swing > 2.0, "102/103, Fast: both tremolo drums, 102 %.1f dB, 103 %.1f dB", trem102.swing, trem103.swing);
                const auto flutes = play (LE::Slow, true, true, false, true), flutesOff = play (LE::Slow, false, true, false, true);
                CHECK (std::abs (flutes.level - flutesOff.level) < 0.01 && flutes.swing < 0.1, "102/103: the 102 alone has no celeste (%.2f dB)", flutes.level - flutesOff.level);
                CHECK (still.finite && celeste.finite && trem102.finite && trem103.finite, "102/103: finite");
                // every switch while a note plays: no step beyond the ones the same sound makes by itself
                for (int what = 0; what < 6; ++what)
                {
                    LE e2; e2.setInternal (true); e2.setSpeed (what == 1 ? LE::Fast : LE::Slow); e2.setSpeakerVoicing (SP::Unit102); e2.setCeleste (what != 2); e2.prepare (SR);
                    auto tone = sine (1000.0, 1.0, 0.3f);
                    std::vector<float> a1 (tone.size()), b1 (tone.size());
                    const int half = (int) tone.size() / 2;
                    e2.process (tone.data(), nullptr, a1.data(), b1.data(), half);
                    if (what < 2) e2.setSpeed (what == 0 ? LE::Fast : LE::Slow);
                    else if (what < 4) e2.setCeleste (what == 2);
                    else if (what == 4) e2.setSpeakerVoicing (SP::Unit14L);
                    else e2.setInternal (false);
                    e2.process (tone.data() + half, nullptr, a1.data() + half, b1.data() + half, half);
                    float jump = 0, own = 0;
                    for (int i = 4800; i < 2 * half; ++i)
                    {
                        const float d = std::abs (a1[(size_t) i] - a1[(size_t) i - 1]);
                        if (i >= half - 10 && i < half + 1500) jump = std::max (jump, d); else own = std::max (own, d);
                    }
                    static const char* names[] = { "tremolo on", "tremolo off", "celeste on", "celeste off", "to the 14L-2S", "to Stereo" };
                    CHECK (jump < 1.3f * own, "102/103, %s while playing: largest step %.4f (the sound's own %.4f)", names[what], jump, own);
                }
            }
            auto t1 = sine (1000.0, 0.5, 0.3f);
            for (int v = SP::JensenIdeal; v < SP::kNumVoicings; ++v)
            {
                leslie::LeslieEngine sw; sw.setInternal (true); sw.setFast (false); sw.setSpeakerVoicing (SP::Festival); sw.prepare (SR);
                std::vector<float> a1 (t1.size()), b1 (t1.size());
                sw.process (t1.data(), a1.data(), b1.data(), 12000);
                sw.setSpeakerVoicing (v);
                sw.process (t1.data() + 12000, a1.data() + 12000, b1.data() + 12000, (int) t1.size() - 12000);
                float jump = 0; for (size_t i = 11000; i < 13000; ++i) jump = std::max (jump, std::abs (a1[i] - a1[i - 1]));
                float own = 0; for (size_t i = 6000; i < 11000; ++i) own = std::max (own, std::abs (a1[i] - a1[i - 1]));
                CHECK (jump < 1.6f * own, "switching to %s while playing: largest step %.4f (tone's own %.4f)", SP::driver (v)->name, jump, own);
            }
        }

        // switching Internal <-> External fades (no step)
        {
            rs.setInternal (false); rs.setFast (false); rs.prepare (SR);
            x = sine (1000.0, 0.5, 0.5f);
            std::vector<float> a (x.size()), b (x.size());
            rs.process (x.data(), a.data(), b.data(), 12000);
            rs.setInternal (true);
            rs.process (x.data() + 12000, a.data() + 12000, b.data() + 12000, (int) x.size() - 12000);
            float jump = 0; for (size_t i = 11990; i < 12100; ++i) jump = std::max (jump, std::abs ((a[i] - a[i - 1]) - (x[i] - x[i - 1])));
            CHECK (jump < 0.02f, "External -> Internal fades in (largest extra step %.4f)", jump);
        }

        // demos: the same full registration dry, through the slow rotor, and slow -> fast -> slow
        {
            Engine e; e.prepare (SR); Settings s;
            s.voice[0] = 0; s.voice[kVoiceSwellBase + 5] = 1; s.voice[kVoiceSwellBase + 12] = 1; s.voice[kVoiceSwellBase + 6] = 1;
            s.voice[kVoiceGreatBase + 1] = 1; s.vibOn = false; s.brillianceFull = true; s.pedBourdon = true;
            e.setSettings (s);
            std::vector<Ev> ev;
            chord (ev, 0.2, 3.0, 1, { 16, 19, 24 }); chord (ev, 0.2, 3.0, 2, { 0 }); chord (ev, 0.2, 1.6, 0, { 40, 43 }); chord (ev, 1.6, 3.0, 0, { 45, 48 });
            chord (ev, 3.0, 6.0, 1, { 17, 21, 24 }); chord (ev, 3.0, 6.0, 2, { 5 }); chord (ev, 3.0, 4.5, 0, { 45, 48 }); chord (ev, 4.5, 6.0, 0, { 41, 45 });
            chord (ev, 6.0, 9.0, 1, { 19, 23, 26 }); chord (ev, 6.0, 9.0, 2, { 7 }); chord (ev, 6.0, 9.0, 0, { 43, 47, 50 });
            sortEv (ev);
            const auto dry = renderScore (e, ev, 10.0);
            writeWavStereo (outDir + "/leslie_externa.wav", dry, dry);
            rs.setInternal (true); rs.setFast (false); rs.prepare (SR);
            run (rs, dry, l, r);
            writeWavStereo (outDir + "/leslie_embutido_lento.wav", l, r);
            rs.prepare (SR);
            const size_t sw1 = (size_t) (3.0 * SR), sw2 = (size_t) (6.5 * SR);
            rs.process (dry.data(), l.data(), r.data(), (int) sw1);
            rs.setFast (true);
            rs.process (dry.data() + sw1, l.data() + sw1, r.data() + sw1, (int) (sw2 - sw1));
            rs.setFast (false);
            rs.process (dry.data() + sw2, l.data() + sw2, r.data() + sw2, (int) (dry.size() - sw2));
            writeWavStereo (outDir + "/leslie_embutido_lento_rapido_lento.wav", l, r);
            // STOP in the middle: fast, stop at 2 s (coasts about 7 s and rests), fast again at 11.5 s
            std::vector<float> held;
            {
                std::vector<Ev> ev2;
                chord (ev2, 0.2, 14.0, 1, { 17, 21, 24 }); chord (ev2, 0.2, 14.0, 2, { 5 }); chord (ev2, 0.2, 14.0, 0, { 41, 45, 48 });
                sortEv (ev2);
                held = renderScore (e, ev2, 15.0);
            }
            l.assign (held.size(), 0.0f); r.assign (held.size(), 0.0f);
            for (int mode = 0; mode < 2; ++mode)
            {
                rs.setInternal (true); rs.setSpeed (leslie::LeslieEngine::Fast); rs.prepare (SR);
                const size_t a1 = (size_t) (2.0 * SR), a2 = (size_t) (11.5 * SR);
                rs.process (held.data(), l.data(), r.data(), (int) a1);
                rs.setSpeed (mode == 0 ? leslie::LeslieEngine::Slow : leslie::LeslieEngine::Stop);
                rs.process (held.data() + a1, l.data() + a1, r.data() + a1, (int) (a2 - a1));
                rs.setSpeed (leslie::LeslieEngine::Fast);
                rs.process (held.data() + a2, l.data() + a2, r.data() + a2, (int) (held.size() - a2));
                writeWavStereo (outDir + (mode == 0 ? "/stop_antes_rapido_lento_rapido.wav" : "/stop_depois_rapido_parado_rapido.wav"), l, r);
            }
        }
    }


    // ------------------------------------------------ editor note queue (standalone computer keyboard)
    {
        std::printf ("\n-- editor note queue\n");
        // order kept
        {
            UiNoteQueue q; std::vector<int> got;
            q.push (0, 10, true); q.push (0, 10, false); q.push (2, 5, true);
            q.drain ([&] (int d, int k) { got.push_back (d * 1000 + k); }, [&] (int d, int k) { got.push_back (-(d * 1000 + k)); });
            CHECK (got == std::vector<int> ({ 10, -10, 2005 }), "events come out in order");
        }
        // overflow: far more events than fit while the audio thread is not reading (audio stopped);
        // until 0.8.4 the ring went round over unread events and could leave a note stuck
        {
            UiNoteQueue q; bool held[3][128] {}; int refused = 0;
            for (int i = 0; i < 1000; ++i) { const int k = 24 + i % 13; if (! q.push (0, k, true)) ++refused; if (! q.push (0, k, false)) ++refused; }
            q.push (0, 30, true);   // refused too: still full
            q.drain ([&] (int d, int k) { held[d][k] = true; }, [&] (int d, int k) { held[d][k] = false; });
            int stuck = 0; for (auto& d : held) for (bool h : d) stuck += h ? 1 : 0;
            CHECK (refused > 0 && stuck == 0, "full queue: %d events refused, %d notes left sounding (0 expected)", refused, stuck);
            q.push (0, 40, true); int n = 0;
            q.drain ([&] (int, int k) { n += k == 40 ? 1 : 100; }, [&] (int, int) { n += 100; });
            CHECK (n == 1, "after an overflow the queue works again");
        }
        static std::atomic<int> refusedPush { 0 };
        #define CHECK_QUIET(cond) do { if (! (cond)) ++refusedPush; } while (0)
        // a producer thread playing fast against the audio thread reading in blocks: every key
        // ends where the producer left it
        {
            UiNoteQueue q; std::atomic<bool> done { false }; std::atomic<long> taken { 0 }; bool held[3][128] {}; bool want[3][128] {};
            std::thread producer ([&]
            {
                std::mt19937 rng (5);
                for (long i = 0; i < 200000; ++i)
                {
                    const int d = (int) (rng() % 3), k = (int) (rng() % 61); const bool on = ! want[d][k];
                    while (i - taken.load() >= (long) UiNoteQueue::kSize) std::this_thread::yield();   // never full: no event may be refused here
                    CHECK_QUIET (q.push (d, k, on));
                    want[d][k] = on;
                }
                done = true;
            });
            auto drain = [&]
            {
                long n = 0;
                q.drain ([&] (int d, int k) { held[d][k] = true; ++n; }, [&] (int d, int k) { held[d][k] = false; ++n; });
                taken += n;   // after drain has given the slots back
            };
            while (! done) { drain(); std::this_thread::yield(); }
            producer.join(); drain();
            int wrong = 0; for (int d = 0; d < 3; ++d) for (int k = 0; k < 128; ++k) wrong += held[d][k] != want[d][k] ? 1 : 0;
            CHECK (wrong == 0 && refusedPush == 0 && taken == 200000, "two threads, 200000 events: %d keys in the wrong state, %d refused, %ld taken", wrong, refusedPush.load(), taken.load());
        }
    }

    // ------------------------------------------------ sample rates and block sizes
    // The whole chain (organ, tube stages, Leslie) at the rates hosts use, oversampling off and at
    // 16x, rendered in blocks of 512, of 1 sample and of random sizes: the output must be the same
    // sample for sample whatever the blocks, finite, and at the same level at every rate.
    {
        std::printf ("\n-- sample rates and block sizes\n");
        struct Rig { Engine e; tube::TubeAmp t; leslie::LeslieEngine l; };
        auto render = [] (double sr, int os, int block, unsigned seed, std::vector<float>& outL)
        {
            auto g = std::make_unique<Rig>();
            g->e.prepare (sr); g->t.setOversampling (os); g->t.setDriveDb (24.0f); g->t.prepare (sr);
            g->l.setInternal (true); g->l.setFast (true); g->l.prepare (sr);
            Settings s; for (auto& v : s.voice) v = 1.0f;
            s.vibOn = s.sustOn = s.aocOn = s.pedBourdon = s.pedStringBass = true; s.driveDb = 24.0f;
            g->e.setSettings (s);
            const long n = (long) (1.0 * sr), on = (long) (0.05 * sr), off = (long) (0.6 * sr);
            std::vector<float> m (4096), r ((size_t) n); outL.assign ((size_t) n, 0.0f);
            std::mt19937 rng (seed); long pos = 0;
            while (pos < n)
            {
                if (pos == on || pos == off)
                {
                    for (int k : { 0, 12, 19, 24, 28, 31, 36, 48 }) { if (pos == on) g->e.noteOn (0, k); else g->e.noteOff (0, k); }
                    if (pos == on) { g->e.noteOn (1, 12); g->e.noteOn (2, 0); } else { g->e.noteOff (1, 12); g->e.noteOff (2, 0); }
                }
                long end = std::min (n, pos + (block > 0 ? block : 1 + (long) (rng() % 2048)));
                if (pos < on && end > on) end = on;
                if (pos < off && end > off) end = off;
                const int k = (int) (end - pos);
                g->e.render (m.data(), k, g->t);
                g->l.process (m.data(), outL.data() + pos, r.data() + pos, k);
                pos = end;
            }
        };
        double refRms = 0.0;
        const double rates[] = { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 };
        for (int os : { 1, 16 })
            for (double sr : rates)
            {
                if (os == 16 && sr != 48000.0 && sr != 192000.0) continue;
                std::vector<float> a, b, c;
                render (sr, os, 512, 1, a); render (sr, os, 1, 1, b); render (sr, os, 0, 7, c);
                bool finite = true; float diff = 0.0f; double e = 0.0; long ne = 0;
                for (size_t i = 0; i < a.size(); ++i)
                {
                    finite = finite && std::isfinite (a[i]) && std::isfinite (b[i]) && std::isfinite (c[i]);
                    diff = std::max ({ diff, std::fabs (a[i] - b[i]), std::fabs (a[i] - c[i]) });
                    if (i > (size_t) (0.15 * sr) && i < (size_t) (0.55 * sr)) { e += (double) a[i] * a[i]; ++ne; }
                }
                const double rms = 10.0 * std::log10 (e / (double) ne + 1e-30);
                if (refRms == 0.0) refRms = rms;
                CHECK (finite && diff == 0.0f && std::fabs (rms - refRms) < 0.5,
                       "%.1f kHz, oversampling %dx: blocks of 512 / 1 / random give the same samples (max diff %.1e), level %+.2f dB against 48 kHz",
                       sr / 1000.0, os, (double) diff, rms - refRms);
            }
    }

    // ---- the H25R's Wow Wow, played with the foot (see dsp/PedalWow.h; 2026-12-30)
    {
        std::printf ("\nPedal Wow Wow (H25R)\n");
        for (double sr : { 44100.0, 48000.0, 192000.0 })
            for (double foot : { 0.0, 0.5, 1.0 })
            {
                PedalWow w; w.prepare (sr); w.set (true, (float) foot);
                for (int i = 0; i < (int) (0.5 * sr); ++i) { w.tick(); w.process (0, 0.0f); }
                double best = 0.0, at = 0.0;
                for (double f = 200.0; f < 3200.0; f *= 1.03)
                {
                    double top = 0.0;
                    for (int i = 0; i < (int) (0.12 * sr); ++i)
                    {
                        w.tick();
                        const double y = std::fabs (w.process (0, (float) std::sin (2.0 * 3.14159265358979 * f * i / sr)));
                        if (i > (int) (0.08 * sr)) top = std::max (top, y);
                    }
                    if (top > best) { best = top; at = f; }
                }
                CHECK (std::fabs (at / PedalWow::peakHz (foot) - 1.0) < 0.05, "%.1f kHz, foot at %.1f: the peak is at %.0f Hz (%.0f)", sr / 1000.0, foot, at, PedalWow::peakHz (foot));
            }
        struct Take { std::vector<float> x; };
        auto play = [] (bool on, int division, int block, int moves)   // moves: 0 the foot stays, 1 it sweeps, 2 the switch goes on and off
        {
            Engine e; Settings s;
            s.voice[kVoiceSwellBase + 6] = 1.0f; s.voice[kVoiceGreatBase + 2] = 1.0f; s.pedBourdon = true; s.pedalWow = on;
            e.setSettings (s); e.prepare (48000.0); e.setWowPedal (0.5f);
            e.noteOn (division, division == Engine::kPedal ? 5 : 30);
            Take t; t.x.resize (48000);
            for (int n = 0; n < 48000; n += block)
            {
                const int step = n / 480 * 480;   // the foot moves every 10 ms, whatever the block
                if (moves == 1 && n == step) e.setWowPedal ((float) (0.5 + 0.5 * std::sin (step / 48000.0 * 12.0)));
                if (moves == 2 && n % 4800 == 0) { s.pedalWow = (n / 4800) % 2 == 1; e.setSettings (s); }
                e.render (t.x.data() + n, std::min (block, 48000 - n));
            }
            return t.x;
        };
        auto differ = [] (const std::vector<float>& a, const std::vector<float>& b) { float d = 0.0f; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, std::fabs (a[i] - b[i])); return d; };
        CHECK (differ (play (true, Engine::kUpper, 60, 0), play (false, Engine::kUpper, 60, 0)) > 0.01f, "it filters the Swell");
        CHECK (differ (play (true, Engine::kLower, 60, 0), play (false, Engine::kLower, 60, 0)) > 0.01f, "and the Great");
        CHECK (differ (play (true, Engine::kPedal, 60, 0), play (false, Engine::kPedal, 60, 0)) == 0.0f, "but not the pedals");
        CHECK (differ (play (true, Engine::kUpper, 480, 1), play (true, Engine::kUpper, 1, 1)) < 1.0e-5f, "a moving foot sounds the same whatever the block size");
        auto step = [] (const std::vector<float>& x) { float d = 0.0f; for (size_t i = 9600; i < x.size(); ++i) d = std::max (d, std::fabs (x[i] - x[i - 1])); return d; };
        const float still = std::max (step (play (false, Engine::kUpper, 60, 0)), step (play (true, Engine::kUpper, 60, 0)));
        const float switched = step (play (false, Engine::kUpper, 60, 2)), swept = step (play (true, Engine::kUpper, 60, 1));
        CHECK (switched < 1.3f * still, "no click when it is switched under a held note (steps of %.4f, %.4f without)", switched, still);
        CHECK (std::isfinite (swept) && swept < 2.5f * still, "nor while the foot sweeps (%.4f)", swept);
    }

    // ---- the H25R's Trombone 16' and Bass Guitar 8' of the pedals (see dsp/PedalH25R.h; 2026-12-31)
    {
        std::printf ("\nPedal Trombone 16' and Bass Guitar 8' (H25R)\n");
        enum { Bourdon, Trombone, Guitar };
        auto play = [] (int voice, double sr, int pedal, int block)   // held .6 s, again after .1 s of rest
        {
            Engine e; Settings s; s.pedLevel = 2;
            (voice == Bourdon ? s.pedBourdon : voice == Trombone ? s.pedTrombone : s.pedBassGuitar) = true;
            e.setSettings (s); e.prepare (sr);
            const int n1 = (int) (sr / 100.0) * 10;   // .1 s
            std::vector<float> x ((size_t) n1 * 13);
            for (int n = 0; n < (int) x.size(); )
            {
                if (n == 0 || n == 7 * n1) e.noteOn (Engine::kPedal, pedal);
                if (n == 6 * n1) e.noteOff (Engine::kPedal, pedal);
                const int len = std::min ({ block, (int) x.size() - n, n1 - n % n1 });
                e.render (x.data() + n, len);
                n += len;
            }
            return x;
        };
        auto level = [] (const std::vector<float>& x, int tenth) { const size_t n = x.size() / 13; double e = 0.0; for (size_t i = n * (size_t) tenth; i < n * (size_t) (tenth + 1); ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / (double) n + 1.0e-20); };
        for (int pedal : { 0, 12, 24 })
        {
            const auto b = play (Bourdon, 48000.0, pedal, 64), t = play (Trombone, 48000.0, pedal, 64), g = play (Guitar, 48000.0, pedal, 64);
            CHECK (std::fabs (level (t, 4) - level (b, 4)) < 8.0, "pedal %d: the Trombone is as loud as the Bourdon (%+.1f dB)", pedal, level (t, 4) - level (b, 4));
            CHECK (std::fabs (level (t, 5) - level (t, 2)) < 1.5, "and holds (%+.1f dB)", level (t, 5) - level (t, 2));
            CHECK (level (g, 0) - level (g, 2) > 15.0, "the Bass Guitar dies away under a held pedal (%.1f, then %.1f dB)", level (g, 0), level (g, 2));
            CHECK (std::fabs (level (g, 7) - level (g, 0)) < 2.5, "and is struck again by the next one (%.1f dB)", level (g, 7));
            for (int voice : { Trombone, Guitar })
            {
                const auto& ref = voice == Trombone ? t : g;
                const auto one = play (voice, 48000.0, pedal, 1), fast = play (voice, 192000.0, pedal, 64);
                float d = 0.0f; for (size_t i = 0; i < one.size(); ++i) d = std::max (d, std::fabs (one[i] - ref[i]));
                CHECK (d < 1.0e-6f && std::fabs (level (fast, 0) - level (ref, 0)) < 1.0, "the same whatever the block (%.1e) and the sample rate (%+.2f dB at 192 kHz)", (double) d, level (fast, 0) - level (ref, 0));
            }
        }
    }

    // ---- the H25R's own strings, reeds and diapason (kH25RComps; 2026-12-31)
    {
        std::printf ("\nStrings and reeds with the Organ on H25R\n");
        const int G = kVoiceGreatBase;
        const struct { int voice; const char* name; } tabs[] = { { 2, "Trombone 16'" }, { 3, "Cello 16'" }, { 6, "String 8'" }, { 7, "Clarinet 8'" }, { 8, "Trumpet 8'" },
            { 10, "Oboe 8'" }, { 13, "String 4'" }, { G + 2, "Great Diapason 8'" }, { G + 3, "Viola 8'" }, { G + 5, "Cornet 8'" }, { G + 7, "French Horn 8'" }, { G + 9, "Vox Humana 8'" }, { G + 12, "Great String 4'" } };
        auto play = [] (int voice, int organ, int key)
        {
            Engine e; Settings s; s.voice[voice] = 1.0f; s.generator = organ; s.diodeKeying = organ == GenH25R; s.swellVolFull = s.greatVolFull = s.brillianceFull = true;
            e.setSettings (s); e.prepare (48000.0); e.noteOn (kVoices[voice].manual == Lower ? Engine::kLower : Engine::kUpper, key);
            std::vector<float> x (14400); e.render (x.data(), (int) x.size()); x.erase (x.begin(), x.begin() + 4800);
            return x;
        };
        auto rms = [] (const std::vector<float>& x) { double e = 0.0; for (float v : x) e += (double) v * v; return 10.0 * std::log10 (e / (double) x.size() + 1.0e-20); };
        auto part = [] (const std::vector<float>& x, double hz)   // one partial, in dB
        {
            double a = 0.0, b = 0.0; const double w = 2.0 * 3.14159265358979 * hz / 48000.0;
            for (size_t i = 0; i < x.size(); ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * (double) i / (double) x.size()); a += h * x[i] * std::cos (w * (double) i); b += h * x[i] * std::sin (w * (double) i); }
            return 10.0 * std::log10 (a * a + b * b + 1.0e-20);
        };
        for (const auto& t : tabs)
        {
            double sum = 0.0; int n = 0;
            for (int k = 0; k < kNumKeys; k += 10, ++n) sum += rms (play (t.voice, GenH25R, k)) - rms (play (t.voice, GenLincolnwood, k));
            CHECK (rewiredOn (GenH25R, t.voice) && ! rewiredOn (GenLincolnwood, t.voice) && std::fabs (sum / n) < 3.0, "%s: wired as on the H25R, as loud as before on average (%+.1f dB)", t.name, sum / n);
        }
        // key C3 (Lowrey's), 8' at 261.6 Hz: the 4' and 2' collectors bring the even partials, which the dividers' waves hardly have
        const auto str = play (6, GenH25R, 24), cla = play (7, GenH25R, 24);
        CHECK (part (str, 1046.5) - part (str, 261.6) > part (cla, 1046.5) - part (cla, 261.6) + 6.0, "String 8' has the 2' in it (4th partial %.1f dB), the Clarinet has not (%.1f dB)",
               part (str, 1046.5) - part (str, 261.6), part (cla, 1046.5) - part (cla, 261.6));
    }

    // ---- the H25R's last tabs: Diapason 8', Octave 4', Xylophone, the Great's Sustain, the pedals' Flute 8' (2026-12-31)
    {
        std::printf ("\nDiapason, Octave, Xylophone, Great Sustain, Pedal Flute (H25R)\n");
        const int G = kVoiceGreatBase;
        auto play = [] (int organ, int division, int key, float held, float all, auto&& set)
        {
            Engine e; Settings s; s.generator = organ; s.diodeKeying = organ == GenH25R; s.swellVolFull = s.greatVolFull = true; set (s);
            e.setSettings (s); e.prepare (48000.0); e.noteOn (division, key);
            std::vector<float> x ((size_t) (all * 48000.0f)); const int n = (int) (held * 48000.0f);
            e.render (x.data(), n); e.noteOff (division, key); e.render (x.data() + n, (int) x.size() - n);
            return x;
        };
        auto level = [] (const std::vector<float>& x, double from) { double e = 0.0; const size_t i0 = (size_t) (from * 48000.0); for (size_t i = i0; i < i0 + 2400; ++i) e += (double) x[i] * x[i]; return 10.0 * std::log10 (e / 2400.0 + 1.0e-20); };
        for (int organ : { GenLincolnwood, GenH25R })
        {
            const char* name = organ == GenH25R ? "H25R" : "Lincolnwood";
            auto tab = [&] (int voice, int key) { return level (play (organ, kVoices[voice].manual == Lower ? Engine::kLower : Engine::kUpper, key, 0.3f, 0.3f, [voice] (Settings& s) { s.voice[voice] = 1.0f; }), 0.2); };
            double worst = 0.0;
            for (int k = 0; k < kNumKeys; k += 12) worst = std::max (worst, std::fabs (tab (kVoiceSwellDiapason, k) - tab (G + 2, k)));
            CHECK (worst < 2.0, "%s: the Swell's Diapason is as loud as the Great's (%.1f dB apart at most)", name, worst);
            CHECK (std::fabs (tab (kVoiceOctave, 24) - tab (G + 12, 24)) < 8.0, "%s: Octave 4' beside String 4' (%+.1f dB)", name, tab (kVoiceOctave, 24) - tab (G + 12, 24));
            CHECK (std::fabs (tab (kVoiceXylophone, 24) - tab (5, 24)) < 4.0, "%s: Xylophone beside Flute 8' (%+.1f dB)", name, tab (kVoiceXylophone, 24) - tab (5, 24));
            auto great = [&] (bool rings) { return play (organ, Engine::kLower, 24, 0.4f, 2.4f, [&] (Settings& s) { s.voice[G + 1] = 1.0f; s.accompSust = rings; }); };
            const auto off = great (false), on = great (true);
            const double fall = level (on, 0.3) - level (on, 0.6);
            CHECK (level (off, 0.3) - level (off, 0.7) > 60.0 && fall > 3.0 && fall < 15.0 && level (on, 2.3) < -150.0, "%s: Great Sustain rings (%.1f dB down 0.2 s after the key), then ends", name, fall);
            float d = 0.0f; for (size_t i = 0; i < 19200; ++i) d = std::max (d, std::fabs (on[i] - off[i]));
            CHECK (d == 0.0f, "%s: and changes nothing under a held key", name);
        }
        auto pedal = [&] (bool bourdon, bool flute) { return level (play (GenH25R, Engine::kPedal, 5, 0.3f, 0.3f, [&] (Settings& s) { s.pedBourdon = bourdon; s.pedFlute = flute; }), 0.2); };
        CHECK (pedal (true, true) - pedal (true, false) > 0.5 && pedal (false, true) < -150.0, "Pedal Flute 8' joins the Bourdon (%+.1f dB), and is silent without it", pedal (true, true) - pedal (true, false));
    }

    // ---- the third organ, the MX-1 (D-600, 1980): integrated circuits (2027-01-02)
    {
        std::printf ("\nOrgan on MX-1\n");
        struct Ev { double at; int key; bool on; };
        auto play = [] (double secs, std::initializer_list<Ev> evs, auto&& set)
        {
            auto e = std::make_unique<Engine>(); Settings s; s.generator = GenMX1; s.diodeKeying = s.keyingMX1 = s.swellVolFull = s.brillianceFull = true; set (s);
            e->setSettings (s); e->prepare (48000.0);
            std::vector<float> x ((size_t) (secs * 48000.0));
            for (int i = 0; i + 48 <= (int) x.size(); i += 48)
            {
                for (const auto& ev : evs) if ((int) (ev.at * 48000.0) / 48 == i / 48) { if (ev.on) e->noteOn (Engine::kUpper, ev.key); else e->noteOff (Engine::kUpper, ev.key); }
                e->render (x.data() + i, 48);
            }
            return x;
        };
        auto level = [] (const std::vector<float>& x, double from, double len = 0.05) { double q = 0.0; const size_t a = (size_t) (from * 48000.0), n = (size_t) (len * 48000.0); for (size_t i = a; i < a + n; ++i) q += (double) x[i] * x[i]; return 10.0 * std::log10 (q / (double) n + 1.0e-20); };
        auto part = [] (const std::vector<float>& x, double hz)   // over its second half, in dB
        {
            double a = 0.0, b = 0.0; const double w = 2.0 * 3.14159265358979 * hz / 48000.0; const size_t from = x.size() / 2, n = x.size() - from;
            for (size_t i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * (double) i / (double) n); a += h * x[from + i] * std::cos (w * (double) i); b += h * x[from + i] * std::sin (w * (double) i); }
            return 10.0 * std::log10 (a * a + b * b + 1.0e-20);
        };
        auto tab = [] (int v) { return [v] (Settings& s) { s.voice[v] = 1.0f; }; };

        // its flutes: three pole filters over square waves, nearly sines (computed from Dwg. 4: -30 to -44 dB in most of the compass)
        for (int k : { 24, 36, 48 })
        {
            const auto x = play (1.0, { { 0.0, k, true } }, tab (5));
            const double hz = 65.4064 * std::pow (2.0, k / 12.0), third = part (x, 3.0 * hz) - part (x, hz);
            CHECK (third < -28.0 && third > -46.0, "MX-1 Flute 8', key %d: the third harmonic %.1f dB down", k, -third);
        }
        // the tabs it has not, from its own strings, Percussion and Symphonizers: their networks solved as drawn (Dwg. 7, 25 and 27), in dB
        {
            struct Ref { int voice; const char* name; double at[6]; };   // 262, 523, 1000, 2000, 4000, 8000 Hz
            static constexpr Ref refs[] = {
                { PresetsMX1::Cello, "Cello", { -10.7, -10.3, -10.1, -10.1, -10.1, -10.1 } }, { PresetsMX1::Accordion, "Accordion", { -11.8, -7.9, -6.1, -5.6, -6.5, -9.1 } },
                { PresetsMX1::Guitar, "Guitar", { -14.7, -9.1, -4.7, -1.7, -0.5, -0.1 } }, { PresetsMX1::Harpsichord, "Harpsichord", { -8.9, -10.7, -17.8, -13.5, -10.1, -8.6 } },
                { PresetsMX1::Oboe, "Oboe", { -7.6, 1.1, 14.4, -6.4, 2.0, -15.7 } }, { PresetsMX1::EnglishHorn, "English Horn", { -23.4, -11.3, 4.7, -6.8, -14.6, -21.1 } },
                { PresetsMX1::Saxophone, "Saxophone", { 2.6, 4.3, -5.5, 0.9, -14.3, -10.7 } }, { PresetsMX1::FrenchHorn, "French Horn", { -17.2, -2.5, -16.8, -35.8, -52.1, -69.6 } } };
            static constexpr double hz[6] = { 262, 523, 1000, 2000, 4000, 8000 };
            for (const auto& r : refs)
            {
                auto f = std::make_unique<PresetsMX1>(); f->prepare (384000.0);
                std::vector<float> y (65536);
                for (size_t i = 0; i < y.size(); ++i) { float in[PresetsMX1::kNumVoices] {}; in[r.voice] = i == 0 ? 1.0f : 0.0f; y[i] = f->process (in, 1.0e-12f); }
                double worst = 0.0;
                for (int h = 0; h < 6; ++h)
                {
                    double a = 0.0, b = 0.0; const double w = 2.0 * 3.14159265358979 * hz[h] / 384000.0;
                    for (size_t i = 0; i < y.size(); ++i) { a += y[i] * std::cos (w * (double) i); b += y[i] * std::sin (w * (double) i); }
                    worst = std::max (worst, std::fabs (10.0 * std::log10 (a * a + b * b + 1.0e-20) - r.at[h]));
                }
                CHECK (worst < 0.7, "MX-1 %s: its network, %.2f dB off at most", r.name, worst);
            }
            // the strings have the even harmonics that a square wave lacks, by the octave beside it
            const auto x = play (1.0, { { 0.0, 24, true } }, tab (6));
            const double f0 = 261.626;
            CHECK (part (x, 2.0 * f0) > part (x, f0) - 20.0, "MX-1 String 8': the octave in it, %.1f dB", part (x, 2.0 * f0) - part (x, f0));
            for (int v : { 3, 6, 8, 9, 10, 13, 19, 20, 22, 45 })
            {
                const auto y = play (0.5, { { 0.02, 24, true } }, tab (v));
                const double loud = level (y, 0.2);
                CHECK (loud > -55.0 && loud < -15.0, "MX-1, voice %d: it sounds, %.1f dB", v, loud);
            }
        }
        // no coils, and only the 1' comes round again, on its last octave
        bool coils = false, folds = true;
        for (int k = 0; k < kNumKeys; ++k)
        {
            for (int f = 0; f < kNumFootages; ++f) if (mapFootage (k, (Footage) f, GenMX1).coil != NoCoil) coils = true;
            for (Footage f : { F8, F4, F2 }) if (mapFootage (k, f, GenMX1).octShift != 0) folds = false;
            if ((mapFootage (k, F1, GenMX1).octShift != 0) != (k >= 49)) folds = false;
        }
        CHECK (! coils, "MX-1: no doubler coils");
        CHECK (folds, "MX-1: 8', 4' and 2' never fold back, the 1' from C#5 on");

        // the keys' sustain
        auto tail = [&] (bool sus, bool lng) { return play (3.0, { { 0.0, 36, true }, { 0.5, 36, false } }, [=] (Settings& s) { s.voice[5] = 1.0f; s.sustOn = sus; s.sustLong = lng; }); };
        const auto off = tail (false, false), med = tail (true, false), lng = tail (true, true);
        const double held = level (off, 0.4);
        std::printf ("info: MX-1 sustain, 1 s after the key: off %.1f, Med %.1f, Long %.1f dB under the held note\n", held - level (off, 1.5), held - level (med, 1.5), held - level (lng, 1.5));
        CHECK (held - level (off, 0.65) > 50.0, "MX-1: without sustain the note is gone in 0.15 s");
        CHECK (held - level (med, 1.5) > held - level (lng, 1.5) + 5.0 && held - level (lng, 1.5) > 5.0 && held - level (lng, 1.5) < 40.0, "MX-1: Long rings longer than Med.");

        // the Great's keys: 22 uF, out through 1180 ohm, or with the sustain on held up at 11.2 V
        {
            auto great = [] (bool rings, double at)
            {
                auto e = std::make_unique<Engine>(); Settings s; s.generator = GenMX1; s.diodeKeying = s.keyingMX1 = true; s.accompSust = rings;
                e->setSettings (s); e->prepare (48000.0); e->noteOn (Engine::kLower, 24);
                std::vector<float> o (24000); e->render (o.data(), 24000); e->noteOff (Engine::kLower, 24);
                e->render (o.data(), (int) (at * 48000.0));
                return e->lowerKeyLevel (24);
            };
            std::printf ("info: MX-1 Great, .1 s after the key: %.4f, with Sustain %.3f, 1 s %.3f\n", great (false, 0.1), great (true, 0.1), great (true, 0.49));
            CHECK (great (false, 0.15) < 0.01f && great (true, 0.15) > 0.3f && great (true, 0.15) < 0.6f, "MX-1 Great: gone in .15 s, or with Sustain falls at once to about half and rings");
        }

        // its sliders: the sustain's sets the length, at the top the same as Long; the percussion's its volume
        {
            auto rings = [&] (float slider, bool isLong) { return level (play (1.5, { { 0.0, 24, true }, { 0.4, 24, false } }, [=] (Settings& s) { s.voice[5] = 1.0f; s.sustOn = true; s.sustLong = isLong; s.sustainMX1 = slider; }), 0.9); };
            std::printf ("info: MX-1 sustain slider, .5 s after the key: %.1f, %.1f, %.1f, %.1f dB, Long %.1f\n", rings (0.0f, false), rings (0.28f, false), rings (0.5f, false), rings (1.0f, false), rings (0.0f, true));
            CHECK (rings (0.0f, false) < rings (0.28f, false) - 20.0 && rings (0.28f, false) < rings (0.5f, false) - 2.0 && rings (0.5f, false) < rings (1.0f, false) - 2.0
                   && std::fabs (rings (1.0f, false) - rings (0.3f, true)) < 0.1, "MX-1 sustain slider: longer the higher it is, the top is Long");
            auto hit = [&] (float slider) { return level (play (0.3, { { 0.1, 24, true } }, [=] (Settings& s) { s.percussion = 1; s.percussLevelMX1 = slider; }), 0.12, 0.05); };
            CHECK (hit (1.0f) > hit (0.5f) + 5.0 && hit (0.5f) > hit (0.0f) + 15.0, "MX-1 percussion slider: %.1f, %.1f, %.1f dB", hit (0.0f), hit (0.5f), hit (1.0f));
        }

        // its Marimba Repeat: one key alternates with its octave, a chord's notes and their octaves share the two beats
        {
            auto beats = [] (std::initializer_list<int> keys, double seconds)
            {
                auto e = std::make_unique<Engine>(); Settings s; s.generator = GenMX1; s.diodeKeying = s.keyingMX1 = s.repeatOn = true; s.voice[5] = 1.0f; s.repeatPeriod = s.strikePeriod = 0.2;
                e->setSettings (s); e->prepare (48000.0);
                std::vector<float> o (48); for (int b = 0; b < 70; ++b) e->render (o.data(), 48);
                for (int k : keys) e->noteOn (Engine::kUpper, k);
                for (int b = 0; b < (int) (seconds * 1000.0); ++b) e->render (o.data(), 48);
                std::vector<int> on; for (int k = 0; k < kNumKeys; ++k) if (e->upperKeyLevel (k) > 0.9f) on.push_back (k);
                return on;
            };
            using V = std::vector<int>;
            CHECK (beats ({ 36 }, 0.15) == (V { 36 }) && beats ({ 36 }, 0.35) == (V { 24 }) && beats ({ 36 }, 0.55) == (V { 36 }), "MX-1 Marimba Repeat: one key and its octave by turns");
            CHECK (beats ({ 36, 40, 43 }, 0.15) == (V { 28, 36, 43 }) && beats ({ 36, 40, 43 }, 0.35) == (V { 24, 31, 40 }), "MX-1 Marimba Repeat: a chord and its octave below, every other note by turns");
            const auto p = play (1.0, { { 0.05, 24, true } }, [] (Settings& s) { s.percussion = 1; s.repeatOn = s.repeatTogether = true; s.strikePeriod = 0.2; });
            CHECK (level (p, 0.26, 0.03) > level (p, 0.2, 0.03) + 3.0 && level (p, 0.66, 0.03) > level (p, 0.6, 0.03) + 3.0, "MX-1 percussion: the plain repeat strikes it again");
        }

        // the harmonic percussion: alone, over nothing; a new key strikes the held one again
        for (bool third : { false, true })
        {
            auto perc = [&] (int mode) { return play (1.6, { { 0.1, 24, true }, { 1.2, 28, true } }, [=] (Settings& s) { s.percussion = mode; s.percussThird = third; }); };
            const auto sh = perc (1), lo = perc (2);
            const double hz = 65.4064 * 4.0 * (third ? 3.0 : 2.0), struck = level (sh, 0.11);
            CHECK (struck - level (sh, 0.5) > 12.0 && level (lo, 0.5) > level (sh, 0.5) + 5.0, "MX-1 percussion %s: dies away under the key, Long more slowly", third ? "2 2/3'" : "4'");
            auto held1 = std::vector<float> (sh.begin() + 57600 + 480, sh.begin() + 57600 + 480 + 4800), before = std::vector<float> (sh.begin() + 52320, sh.begin() + 57120);
            CHECK (part (held1, hz) > part (before, hz) + 10.0, "MX-1 percussion %s: a new key strikes the held one again (%+.1f dB)", third ? "2 2/3'" : "4'", part (held1, hz) - part (before, hz));
        }

        // its electronic tremolo beats the flutes; the reeds stay out of it; no click as it is switched
        auto trem = [] (int voice, bool on, int speed, std::vector<float>& left, std::vector<float>& right, int key = 36, int organ = GenMX1)
        {
            auto e = std::make_unique<Engine>(); Settings s; s.generator = organ; s.diodeKeying = organ != GenLincolnwood; s.keyingMX1 = organ == GenMX1; s.swellVolFull = s.brillianceFull = true;
            s.voice[voice] = 1.0f; s.stereophaze = on; s.stereophazeSpeed = speed;
            std::vector<float> l (48), r (48), out (48); e->setEnsembleOutputs (l.data(), r.data());
            e->setSettings (s); e->prepare (48000.0); e->noteOn (Engine::kUpper, key);
            for (int b = 0; b < 2000; ++b)
            {
                if (b == 1900) { s.stereophaze = ! on; e->setSettings (s); }   // switched under the note
                e->render (out.data(), 48);
                const bool wrote = e->ensembleWrote();
                for (size_t i = 0; i < 48; ++i) { left.push_back (out[i] + (wrote ? l[i] : 0.0f)); right.push_back (out[i] + (wrote ? r[i] : 0.0f)); }
            }
        };
        auto wobble = [&] (const std::vector<float>& x) { double lo = 1e9, hi = -1e9; for (double t = 1.0; t < 1.88; t += 0.01) { const double l = level (x, t, 0.01); lo = std::min (lo, l); hi = std::max (hi, l); } return hi - lo; };
        auto apart = [] (const std::vector<float>& a, const std::vector<float>& b) { float d = 0.0f; for (size_t i = 24000; i < 90000; ++i) d = std::max (d, std::fabs (a[i] - b[i])); return d; };
        auto step = [] (const std::vector<float>& x, size_t a, size_t b) { float d = 0.0f; for (size_t i = a; i < b; ++i) d = std::max (d, std::fabs (x[i + 1] - x[i])); return d; };
        std::vector<float> dl, dr, wl, wr, rl, rr, ql, qr;
        trem (5, false, 2, dl, dr); trem (5, true, 2, wl, wr); trem (2, false, 2, rl, rr); trem (2, true, 2, ql, qr);
        std::printf ("info: MX-1 tremolo: a flute's level moves %.1f dB (%.1f without it), left and right %.3f apart; %+.1f dB in all\n", wobble (wl), wobble (dl), apart (wl, wr), level (wl, 0.8, 1.0) - level (dl, 0.8, 1.0));
        CHECK (apart (dl, dr) == 0.0f && apart (wl, wr) > 0.01f && wobble (wl) > wobble (dl) + 0.5, "MX-1 tremolo: the flutes turn, each side its own way");
        CHECK (std::fabs (level (wl, 0.8, 1.0) - level (dl, 0.8, 1.0)) < 1.5, "MX-1 tremolo: as loud as without it");
        CHECK (apart (rl, ql) < 1.0e-5f && apart (ql, qr) < 1.0e-5f, "MX-1 tremolo: only the flutes go through it");
        CHECK (step (dl, 91000, 95000) < 1.6f * step (dl, 60000, 90000) && step (wl, 91000, 95000) < 1.6f * step (wl, 60000, 90000), "MX-1 tremolo: no click as it is switched");
        {
            // the lows stay in the middle (one bass amplifier), and the other organs' flutes turn in it too
            auto width = [&] (int key, int organ)
            {
                std::vector<float> l, r, mid, side;
                trem (5, true, 2, l, r, key, organ);
                for (size_t i = 0; i < l.size(); ++i) { mid.push_back (0.5f * (l[i] + r[i])); side.push_back (0.5f * (l[i] - r[i])); }
                // the note's own tone (its harmonics, higher, do go to the sides)
                const double hz = 65.4064 * std::pow (2.0, key / 12.0);
                auto steady = [] (const std::vector<float>& x) { return std::vector<float> (x.begin() + 38400, x.begin() + 86400); };
                return part (steady (side), hz + StereophazeMX1::kFastHz) - part (steady (mid), hz);   // (what swings is beside the tone, a turn away)
            };
            const double low = width (0, GenMX1), high = width (36, GenMX1), lincolnwood = width (36, GenLincolnwood), h25r = width (36, GenH25R);
            std::printf ("info: MX-1 tremolo, a note's own tone, sides against middle: %.1f dB at 65 Hz, %.1f at 523 Hz; Lincolnwood %.1f, H25R %.1f\n", low, high, lincolnwood, h25r);
            CHECK (low < -20.0 && high > low + 12.0, "MX-1 tremolo: the lows in the middle");
            CHECK (lincolnwood > low + 12.0 && h25r > low + 12.0, "MX-1 tremolo: on every organ");
        }

        // its two 16' reeds: on this organ only, and about as loud as its Trombone 16'
        for (int v : { kVoiceClarinet16, kVoiceCornet16 })
        {
            double d = 0.0; int n = 0; bool silent = true;
            for (int k = 6; k < kNumKeys; k += 12, ++n)
            {
                d += level (play (0.4, { { 0.0, k, true } }, tab (v)), 0.3) - level (play (0.4, { { 0.0, k, true } }, tab (2)), 0.3);
                for (int organ : { (int) GenLincolnwood, (int) GenH25R })
                    for (float x : play (0.4, { { 0.0, k, true } }, [v, organ] (Settings& s) { s.voice[v] = 1.0f; s.generator = organ; s.diodeKeying = organ == GenH25R; s.keyingMX1 = false; })) silent = silent && std::fabs (x) < 1.0e-6f;
            }
            CHECK (silent, "voice %d: silent on the SSO-25 and the H25R", v);
            CHECK (std::fabs (d / n) < 5.0, "MX-1, voice %d: about as loud as the Trombone 16' (%+.1f dB)", v, d / n);
        }

        // the same tab is about as loud as on the SSO-25
        for (int v : { 2, 3, 7, 10, kVoiceEffectBase + 2, kVoiceChimes, kVoiceXylophone })
        {
            double d = 0.0; int n = 0;
            for (int k = 6; k < kNumKeys; k += 12, ++n)
                d += level (play (0.4, { { 0.0, k, true } }, tab (v)), 0.3) - level (play (0.4, { { 0.0, k, true } }, [v] (Settings& s) { s.voice[v] = 1.0f; s.generator = GenLincolnwood; s.diodeKeying = s.keyingMX1 = false; }), 0.3);
            CHECK (std::fabs (d / n) < 3.0, "MX-1, voice %d: as loud as the SSO-25's on average (%+.1f dB)", v, d / n);
        }
    }

    // No tab changes its footage with the organ (owner, 2027-01-02): what an organ wires in its own way is the tab's own pitch, or that and the octaves above it
    for (int organ = 1; organ <= 2; ++organ)
        for (int v = 0; v < kNumVoices; ++v)
        {
            if (! rewiredOn (organ, v)) continue;
            constexpr int semitones[kNumFootages] = { -12, 0, 12, 24, 7, 7, 19, 28, 36, 31 };   // in the order of Footage
            int usual = 99, own = 99;
            for (int i = 0; i < kVoices[v].numComps; ++i) usual = std::min (usual, semitones[kVoices[v].comps[i].foot]);
            for (const auto& c : ownWiringOf (organ)) if (c.voice == v) own = std::min (own, semitones[c.foot]);
            if (v == kVoiceClarinet16 || v == kVoiceCornet16) usual = semitones[F16];   // the MX-1's alone
            CHECK (own == usual, "organ %d, voice %d: the same footage as on the SSO-25", organ, v);
        }

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
