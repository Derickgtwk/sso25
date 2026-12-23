#pragma once
// Tube stages of the SSO-25: the manuals' pre-amp (12AX7) and the power amplifier (7591
// push-pull), each run oversampled. Used through TubeAmp.h.
//
// The power amplifier (Dwg. 7/7A; service manual p. 320): a 12AX7 voltage amplifier / phase
// inverter driving two 7591 in push-pull, 36 W, negative feedback from the output transformer's
// secondary to the voltage amplifier's cathode, the 7591 biased at about -19 V from the -31 V
// supply, B+ about 390 V from a voltage doubler (two 150 uF capacitors).
//
// Model:
//  - each 7591 passes a current that follows a 3/2 power of its grid voltage above cut-off. Cut-off
//    from the data sheet (class A1: 300 V screen, -10 V grid, 60 mA, 10 mA/V; with the 3/2 law that
//    puts cut-off 1.5 * 60 / 10 = 9 V below -10 V, about -19 V at 300 V of screen, and it moves with
//    the screen voltage, mu 16.8): about -24 V with the ~390-415 V screens of the Lowrey (Heritage
//    Dwg. 7A prints 415 V). With the -19 V bias, in units of the bias the grid of one tube sits at
//    -1 + g and the other at -1 - g; a tube's current is (g + 0.26)^1.5 and the output is the
//    difference of the two: class AB close to B (both conduct only near zero, so there is a
//    crossover bend that the feedback mostly straightens). Until 2026-12-08 cut-off was a guess,
//    -33 V (0.75), without the data sheet.
//  - the driver cannot take a grid above 0 V (grid current). The 12AX7 cathodyne has a high output
//    impedance and the grid is fed through a coupling capacitor and grid leak, so grid current
//    does not clamp at once: it loads the driver more and more from 30% of the bias on. (Until
//    2026-12-08 the knee started at 80% and was 0.2 wide: with the feedback around it, that made
//    the amp clean right up to the ceiling and then flat, a hard clip that went from no
//    harmonics to a full set of high odd ones within 3 dB of Drive. Owner found it harsh.)
//  - negative feedback: about 20 dB around the whole amp. The amount is not printed; it is worked
//    out from the Heritage (DSO) Dwg. 7A: 18K (with 82 pF) from the secondary straight into the
//    unbypassed cathode of the 12AX7 voltage amplifier (220K plate load, no other cathode resistor),
//    cathodyne, 7591 driven to full power with about its bias: loop gain about 10. Solved exactly
//    into a table (the loop has no memory).
//  - supply sag: hard playing pulls the doubler's B+ down, which lowers the ceiling by up to 8%
//    (fast to drop, slow to recover).
//  - the manuals' pre-amps (ManualPreamp below) are where Drive pushes first; see there.
//  - the nonlinear parts can run oversampled: Off by default (owner, 2026-12-08), 2x/4x/8x/16x in
//    the right-click menu (less at higher host rates): the harmonics the clipping makes above the
//    Nyquist frequency used to fold back into the audio band as tones that are not harmonics of
//    the notes (the "cracked" sound at high Drive).
// Calibrated so a small signal passes at unity gain and the ceiling equals that of the generic
// tanh it replaces (1/1.3), so registrations keep their level.

#include "TubeFilters.h"
#include <cmath>
#include <vector>

namespace lowrey::tube
{
// Chebyshev type I low-pass as a cascade of biquads (transposed direct form II), designed on
// the fly for any sample rate: the anti-imaging / anti-aliasing filter of the oversampler.
struct ChebyLP
{
    static constexpr int kOrder = 10, kSections = kOrder / 2;
    void design (double fc, double fs, double rippleDb)
    {
        const double pi = 3.14159265358979;
        const double eps = std::sqrt (std::pow (10.0, rippleDb / 10.0) - 1.0);
        const double mu = std::asinh (1.0 / eps) / kOrder;
        const double K = std::tan (pi * fc / fs);
        for (int k = 0; k < kSections; ++k)
        {
            const double th = pi * (2.0 * k + 1.0) / (2.0 * kOrder);
            const double re = -std::sinh (mu) * std::sin (th), im = std::cosh (mu) * std::cos (th);
            const double w2 = (re * re + im * im) * K * K, b = -2.0 * re * K;
            const double a0 = 1.0 + b + w2;
            auto& s = sec[k];
            s.b0 = (float) (w2 / a0); s.b1 = 2.0f * s.b0; s.b2 = s.b0;   // unity at DC per section
            s.a1 = (float) (2.0 * (w2 - 1.0) / a0); s.a2 = (float) ((1.0 - b + w2) / a0);
        }
        reset();
    }
    void reset() { for (auto& s : sec) s.z1 = s.z2 = 0.0f; }
    inline float process (float x) noexcept
    {
        for (auto& s : sec)
        {
            const float y = s.b0 * x + s.z1;
            s.z1 = s.b1 * x - s.a1 * y + s.z2;
            s.z2 = s.b2 * x - s.a2 * y;
            x = y;
        }
        return x;
    }
    struct Sec { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0; } sec[kSections];
};

// Runs a function oversampled. The factor is chosen by the user (right-click menu: Off, 2x, 4x,
// 8x, 16x; Off by default) for 44.1/48 kHz; at higher host rates it comes down in proportion
// (4x at 48 kHz = 2x at 96 kHz), never under 1.
struct Oversampler
{
    static int factorFor (int factorAt48k, double sr) noexcept
    {
        int os = factorAt48k < 1 ? 1 : factorAt48k;
        for (double r = sr; r > 60000.0 && os > 1; r *= 0.5) os /= 2;
        return os;
    }
    void prepare (double sr, int factorAt48k)
    {
        os = factorFor (factorAt48k, sr);
        if (os > 1)
        {
            const double fc = std::fmin (0.45 * sr, 20000.0);
            up.design (fc, sr * os, 0.1);
            down.design (fc, sr * os, 0.1);
        }
        reset();
    }
    void reset() { up.reset(); down.reset(); }
    double rate (double sr) const { return sr * os; }

    template <typename F>
    inline float process (float x, F&& f) noexcept
    {
        if (os == 1) return f (x);
        float y = 0.0f;
        for (int k = 0; k < os; ++k)
            y = down.process (f (up.process (k == 0 ? x * (float) os : 0.0f)));   // zero-stuffed, then filtered
        return y;
    }

    int os = 1;
    ChebyLP up, down;
};

// A tube stage (its curve and state) run through an Oversampler, whose factor or tube model can
// change while audio runs: the stage starts on a second lane with the new settings and the state
// of the first, and the two crossfade over 10 ms (the new lane's filters settle within that), so
// the switch does not click. Nothing is allocated. Stage::Model is the tube model it runs.
template <typename Stage>
class Oversampled
{
public:
    using Model = typename Stage::Model;

    void prepare (double sampleRate, int factorAt48k, const Model* m)
    {
        sr = sampleRate;
        fadeLen = (int) (0.010 * sr);
        lane[0].os.prepare (sr, factorAt48k);
        lane[0].st.model = m;
        lane[0].st.setRate (lane[0].os.rate (sr));
        lane[0].st.reset();
        active = 0; fade = 0; factor = pending = factorAt48k; model = pendingModel = m;
    }
    void reset() { for (auto& l : lane) { l.os.reset(); l.st.reset(); } fade = 0; }

    // audio thread (a change asked during a crossfade waits for its end)
    void setFactor (int factorAt48k) noexcept { pending = factorAt48k; }
    void setModel (const Model* m) noexcept   { pendingModel = m; }

    inline float process (float x) noexcept
    {
        if (fade == 0 && (pending != factor || pendingModel != model))
        {
            if (pendingModel == model && Oversampler::factorFor (pending, sr) == lane[active].os.os) factor = pending;   // same rate here
            else
            {
                auto& from = lane[active];
                auto& to = lane[1 - active];
                to.os.prepare (sr, pending);
                to.st = from.st;
                to.st.model = pendingModel;
                to.st.setRate (to.os.rate (sr));
                factor = pending;
                model = pendingModel;
                active = 1 - active;
                fade = fadeLen;
            }
        }
        auto& l = lane[active];
        const float y = l.os.process (x, [&l] (float v) { return l.st (v); });
        if (fade == 0) return y;
        auto& o = lane[1 - active];
        const float yOld = o.os.process (x, [&o] (float v) { return o.st (v); });
        const float t = (float) fade / (float) fadeLen;
        --fade;
        return y + (yOld - y) * t;
    }

private:
    struct Lane { Oversampler os; Stage st; };
    Lane lane[2];
    double sr = 48000.0;
    int active = 0, fade = 0, fadeLen = 480, factor = 4, pending = 4;
    const Model* model = nullptr;
    const Model* pendingModel = nullptr;
};

inline constexpr int kDefaultAmpOversampling = 1;   // Off by default (owner, 2026-12-08)

// A transfer curve kept as a table over [lo, hi], read with linear interpolation (ends held).
struct CurveTable
{
    std::vector<float> v;
    float lo = -1.0f, hi = 1.0f, scale = 1.0f;
    template <typename F> void build (double from, double to, int n, F&& f)
    {
        lo = (float) from; hi = (float) to; scale = (float) (n - 1) / (hi - lo);
        v.resize ((size_t) n);
        for (int i = 0; i < n; ++i) v[(size_t) i] = (float) f (from + (to - from) * i / (n - 1));
    }
    inline float operator() (float x) const noexcept
    {
        if (! (x > lo)) return v.front();   // NaN too: a table index made from it reads far outside the table
        if (x >= hi) return v.back();
        const float f = (x - lo) * scale;
        const int i = (int) f;
        const float t = f - (float) i;
        return v[(size_t) i] + (v[(size_t) i + 1] - v[(size_t) i]) * t;
    }
};

// ------------------------------------------------------------------------- the pre-amp's triode
// The manuals' pre-amps: V72A (upper) and V77A (lower), each half a 12AX7 (Festival p. 318; type
// from the Heritage Dwg. 7A, V53A/V59A there), right after the tone filters, 100K plate load and no
// local feedback: of the tubes between the generator and the power amp, the only ones that can be
// pushed into distortion (the switching pre-amp after them, V68, has 680K from plate to grid
// against 470K in: gain ~1.4 and very linear). One per manual, before the volume
// tabs, so a chord on one manual does not squash or dirty the other (owner, 2026-12-23; before,
// one stage on the sum of the manuals, after the volume tabs, to keep it light). The pedal
// does not go through them (it enters at the switching pre-amp). Drive is gain at their grid.
//
// The tube is a choice (owner, 2026-12-08: right-click menu; Drive keeps its travel, the tube
// decides how it sounds; level compensated, so only the character changes).
//  - 12AX7, the organ's: tanh with a small offset (the grid-current side harder than the cut-off
//    side: some 2nd harmonic), as before the choice existed (bit for bit).
//  - the others: a common-cathode stage solved from the data sheet: plate current
//    K (Vp + mu Vg)^1.5, K from the data sheet's operating point, on its load line (B+ through
//    the plate load), grid current rounding the grid off past 0 V. Output scaled back to unity
//    gain.
//  - same headroom as the 12AX7 (owner, 2026-12-08: with the grid driven by the same volts, the
//    tubes with a larger bias stayed clean over most of Drive's travel, up to 23 dB later than the
//    12AX7, so their distortion could not be explored). Each tube's grid is scaled so that a sine
//    reaches 10% THD (-20 dB, where the crunch is plainly heard) at the same level as through the
//    12AX7, worked out from its own curve when the tables are built. The curve itself is the
//    tube's: the 12AX7 bends early and gently, the others stay cleaner below that point and bend
//    harder past it, each with its own share of 2nd and 3rd harmonics.
//  - 300B: a power triode (Western Electric data sheet: mu 3.85, 300 V, -61 V, 60 mA); matched
//    like the others. (Until 2026-12-08 every grid got the 12AX7's volts and the 300B 6 dB more:
//    it only reached a light crunch at full Drive.)
// Then the coupling capacitor (the asymmetry's DC: 8 Hz). Unity gain for small signals.
struct TriodeModel
{
    const char* name;
    float gain = 0.8f, bias = 0.1f;          // tanh model (12AX7)
    const CurveTable* table = nullptr;       // data-sheet model: grid volts -> normalised output
    float inScale = 1.0f, outScale = 1.0f;   // plugin -> grid volts, and back
};

// The 12AX7's static curve: unity slope at rest, no coupling capacitor (u is at the tanh's scale).
inline float tanhTriode (float u, const TriodeModel& m) noexcept
{
    const float t = std::tanh (m.bias);
    return (std::tanh (u + m.bias) - t) / (1.0f - t * t);
}

struct TriodeSpec { const char* name; double mu, vpDs, vgDs, ipDs, bPlus, rLoad, bias; };

// Data-sheet points (plate V, grid V, plate mA) and the stage they sit in. Small triodes: the
// organ's 100K plate load from about 250 V, at their own usual bias. Sources: 6SN7GT Tung-Sol
// (owner's upload), 300B Western Electric (owner's upload); 12AT7 from the RCA/GE data sheets as
// commonly published. Owner (2026-12-09): only these four (with the 12AX7); the 5751, 12AY7 and
// 12AU7 were taken out, as they sounded too close to the 300B, 6SN7 and 12AT7 (see
// kRemovedTriodes for where saved ones go).
inline constexpr TriodeSpec kTriodeSpecs[] = {
    { "12AT7", 60.0, 250.0,  -2.0, 0.0100, 250.0, 100e3,  -1.5 },
    { "6SN7",  20.0, 250.0,  -8.0, 0.0090, 250.0, 100e3,  -6.0 },
    { "300B",   3.85, 300.0, -61.0, 0.0600, 400.0,  5e3,  -61.0 },
};
inline constexpr int kNumTriodes = 1 + (int) (sizeof (kTriodeSpecs) / sizeof (TriodeSpec));
// Tubes taken out (2026-12-09) -> the closest one left, for presets and projects that saved them.
struct TriodeAlias { const char* removed; const char* now; };
inline constexpr TriodeAlias kRemovedTriodes[] = { { "5751", "300B" }, { "12AY7", "6SN7" }, { "12AU7", "12AT7" } };
inline constexpr double kHeadroomThd = 0.1;   // the level where the tubes are matched: 10% THD

// Total harmonic distortion of a sine of amplitude a through a static curve f (DC left out).
template <typename F>
inline double sineThd (F&& f, double a)
{
    constexpr int n = 2048;
    double sum = 0.0, sum2 = 0.0, c1 = 0.0, s1 = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double ph = 2.0 * 3.14159265358979 * (i + 0.5) / n, y = f (a * std::sin (ph));
        sum += y; sum2 += y * y; c1 += y * std::cos (ph); s1 += y * std::sin (ph);
    }
    const double total = sum2 / n - (sum / n) * (sum / n), fund = 2.0 * (c1 * c1 + s1 * s1) / ((double) n * n);
    return std::sqrt (std::fmax (0.0, total - fund) / fund);
}

// The sine amplitude at which f reaches kHeadroomThd (THD rises with the level).
template <typename F>
inline double headroomOf (F&& f)
{
    double lo = 1e-3, hi = 1e3;
    for (int it = 0; it < 50; ++it)
    {
        const double a = std::sqrt (lo * hi);
        if (sineThd (f, a) < kHeadroomThd) lo = a; else hi = a;
    }
    return std::sqrt (lo * hi);
}

// All the pre-amp tubes, index 0 = 12AX7 (default). Built once, on first use (a few ms): call
// it once off the audio thread (prepare does).
inline const TriodeModel* triodeModels()
{
    struct Holder { std::vector<CurveTable> tables; std::vector<TriodeModel> models; };
    static const Holder h = []
    {
        Holder out;
        out.tables.resize (kNumTriodes - 1);
        out.models.push_back (TriodeModel { "12AX7" });
        const TriodeModel ax7 = out.models[0];
        const double ref = headroomOf ([&ax7] (double u) { return (double) (tanhTriode ((float) u * ax7.gain, ax7) / ax7.gain); });
        for (int i = 0; i < kNumTriodes - 1; ++i)
        {
            const TriodeSpec& t = kTriodeSpecs[i];
            const double K = t.ipDs / std::pow (t.vpDs + t.mu * t.vgDs, 1.5);
            const double b = std::abs (t.bias), w = 0.15 * b;
            auto plate = [&] (double v)   // grid swing (V, from the bias) -> plate voltage
            {
                double g = t.bias + v;
                if (g > 0.0) g = w * std::tanh (g / w);   // grid current
                double lo = 0.0, hi = t.bPlus / t.rLoad;
                for (int it = 0; it < 60; ++it)
                {
                    const double ip = 0.5 * (lo + hi), e = t.bPlus - ip * t.rLoad + t.mu * g;
                    if (K * (e > 0.0 ? e * std::sqrt (e) : 0.0) - ip > 0.0) lo = ip; else hi = ip;
                }
                return t.bPlus - 0.5 * (lo + hi) * t.rLoad;
            };
            const double vp0 = plate (0.0), d = 1e-3 * b;
            const double gain = (plate (-d) - plate (d)) / (2.0 * d);   // inverting stage
            out.tables[(size_t) i].build (-12.0 * b, 4.0 * b, 8192, [&] (double v) { return (vp0 - plate (v)) / gain; });
            TriodeModel m { t.name };
            m.table = &out.tables[(size_t) i];
            // grid volts per unit of the plugin: the same headroom as the 12AX7 (see above)
            const auto& table = *m.table;
            m.inScale = (float) (headroomOf ([&table] (double v) { return (double) table ((float) v); }) / ref);
            m.outScale = 1.0f / m.inScale;
            out.models.push_back (m);
        }
        return out;
    }();
    return h.models.data();
}

class ManualPreamp
{
public:
    void prepare (double sr, int factorAt48k = kDefaultAmpOversampling, int tube = 0)
    {
        tube_.prepare (sr, factorAt48k, triodeModels() + tube);
    }
    void reset() { tube_.reset(); }
    void setOversampling (int factorAt48k) noexcept { tube_.setFactor (factorAt48k); }
    void setTube (int index) noexcept { tube_.setModel (triodeModels() + index); }
    inline float process (float x) noexcept { return tube_.process (x); }

    // the 12AX7's static curve (unity slope at rest, no coupling capacitor), for tests
    static float curve (float u, const TriodeModel& m = TriodeModel { "12AX7" }) noexcept
    {
        return tanhTriode (u, m);
    }

private:
    struct Stage
    {
        using Model = TriodeModel;
        const Model* model = nullptr;
        OnePole coupling;
        void setRate (double fs) { const float z = coupling.z; coupling.setLP (8.0, fs); coupling.z = z; }
        void reset() { coupling.reset(); }
        inline float operator() (float u) noexcept
        {
            if (model->table == nullptr)
                return coupling.hp (curve (u * model->gain, *model)) * (1.0f / model->gain);
            return coupling.hp ((*model->table) (u * model->inScale)) * model->outScale;
        }
    };
    Oversampled<Stage> tube_;
};

// --------------------------------------------------------------------------- the power tubes
// The push-pull pair, its feedback and supply as described at the top. The tubes are a choice
// (owner, 2026-12-08), in the same circuit; level compensated (unity small-signal gain). What
// changes with the tube:
//  - where it sits between cut-off and its bias (class AB closer to A or to B: the crossover),
//    from its data sheet's class A point (cut-off = Vg - 1.5 Ia / gm with the 3/2 law, scaled to
//    the push-pull screen voltage) and its push-pull AB1 bias;
//  - its headroom: the ceiling scales with the square root of its data sheet push-pull power
//    against the 7591's own data sheet 45 W (450/400 V, -21 V, 6.6k; owner, 2026-12-09: sheet
//    against sheet; the 36 W of the Festival manual is the 7591 in the organ's lower B+), so a
//    6L6GC clips about 0.9 dB and a KT88 about 3.5 dB later (the clean part stays at the same
//    level, the peaks are allowed higher).
// Only the tubes with more headroom than the 7591 are kept (owner, 2026-12-09): EL34, 6V6GT and
// KT66 sounded nearly the same as the 7591 or clipped at or before it, so they were taken out.
struct PowerTubeSpec { const char* name; double cutoff; float headroom; };
inline constexpr PowerTubeSpec kPowerTubeSpecs[] = {
    // 7591: -19 V bias, cut-off ~-24 V (see the top). 36 W in the organ, 45 W on its data sheet.
    { "7591",  0.26, 1.0f },
    // 6L6GC: class A 250 V, -14 V, 72 mA, 6 mA/V -> cut-off -32 V at 250 V of screen, -51 V at 400 V;
    // push-pull AB1 450/400 V, -37 V, 55 W.
    { "6L6GC", 0.38, 1.11f },   // sqrt (55 / 45)
    // KT88 (GEC/M-O Valve brief data): 250 V, -15 V, 140 mA, 11.5 mA/V, mu g1g2 8 -> cut-off
    // -33 V at 250 V, -39.5 V at 300 V of screen; push-pull AB1 tetrode fixed bias 560/300 V,
    // -34 V, 100 W.
    { "KT88",  0.16, 1.49f },   // sqrt (100 / 45)
};
inline constexpr int kNumPowerTubes = (int) (sizeof (kPowerTubeSpecs) / sizeof (PowerTubeSpec));
// Tubes taken out (2026-12-09) -> the organ's own 7591, for presets and projects that saved them:
// none had more headroom than the 7591, and the 7591 is also the closest one left to each.
struct PowerTubeAlias { const char* removed; const char* now; };
inline constexpr PowerTubeAlias kRemovedPowerTubes[] = { { "EL34", "7591" }, { "6V6GT", "7591" }, { "KT66", "7591" } };

class PowerAmp
{
public:
    static constexpr double kGridKnee  = 0.3;   // grid current starts loading the driver here (1 = 0 V)
    static constexpr double kGridWidth = 0.7;   // ...and has clamped the grid by about knee + width
    static constexpr double kFeedback  = 10.0;  // loop gain A*beta*f'(0): ~21 dB of feedback (DSO Dwg. 7A)
    static constexpr float  kCeiling   = 1.0f / 1.3f;
    static constexpr float  kSag       = 0.08f;

    // v: the static closed-loop curve (mid band, for tests and analysis); st: the open-loop
    // push-pull pair, grid swing -> output (raw units, odd, so kept for g >= 0).
    struct Model
    {
        const char* name; float headroom; std::vector<float> v; float range = 1.0f, scaleIn = 1.0f;
        std::vector<float> st; float gScale = 1.0f, stMax = 1.0f, A = 1.0f, outScale = 1.0f;
    };

    // All the power tubes, index 0 = 7591 (default). Built once, on first use (about 5 ms each).
    static const Model* models()
    {
        static const std::vector<Model> m = []
        {
            std::vector<Model> out;
            for (auto& t : kPowerTubeSpecs) out.push_back (build (t));
            return out;
        }();
        return m.data();
    }

    void prepare (double sr, int factorAt48k = kDefaultAmpOversampling, int tube = 0) { tubes.prepare (sr, factorAt48k, models() + tube); }
    void reset() { tubes.reset(); }
    void setOversampling (int factorAt48k) noexcept { tubes.setFactor (factorAt48k); }
    void setTube (int index) noexcept { tubes.setModel (models() + index); }

    // one sample through the amp, oversampled (input and output in the plugin's own scale)
    inline float process (float x) noexcept { return tubes.process (x); }

    // the static curve (no sag) of a tube, 7591 by default, for tests
    static float curve (float x, const Model& t0 = models()[0]) noexcept
    {
        const auto& table = t0.v;
        const float p = x * t0.scaleIn;
        const float a = std::abs (p);
        if (! (a < t0.range)) return a != a ? 0.0f : std::copysign (table.back(), x);
        const float f = a * (float) (kTable - 1) / t0.range;
        const int i = (int) f;
        const float t = f - (float) i;
        const float v = table[(size_t) i] + (table[(size_t) i + 1] - table[(size_t) i]) * t;
        return std::copysign (v, x);
    }

private:
    static constexpr int kTable = 4096;
    static constexpr double kStageMax = 6.0;   // grid swing covered by the open-loop table

    // grid swing g -> output of the push-pull pair (open loop, raw units), cut-off c below the bias
    static double grid (double g)
    {
        if (g <= kGridKnee) return g;
        return kGridKnee + kGridWidth * std::tanh ((g - kGridKnee) / kGridWidth);
    }
    static double tube (double g, double c) { const double v = grid (g) + c; return v > 0.0 ? v * std::sqrt (v) : 0.0; }
    static double stage (double g, double c) { return tube (g, c) - tube (-g, c); }

    static Model build (const PowerTubeSpec& spec)
    {
        Model out { spec.name, spec.headroom, {} };
        const double c = spec.cutoff;
        auto& table = out.v;
        float& range = out.range;
        const double slope = 3.0 * std::sqrt (c);              // stage'(0)
        const double A = kFeedback / slope;                    // with beta = 1
        const double yMax = stage (50.0, c);
        // closed loop: y = stage (A (x - y)); y rises with x, find it by bisection
        auto solve = [&] (double x)
        {
            double lo = 0.0, hi = yMax;
            for (int it = 0; it < 60; ++it)
            {
                const double m = 0.5 * (lo + hi);
                if (m - stage (A * (x - m), c) < 0.0) lo = m; else hi = m;
            }
            return 0.5 * (lo + hi);
        };
        const double gain0 = A * slope / (1.0 + A * slope);    // closed-loop small-signal gain
        const double xClip = yMax / gain0;
        const double K = kCeiling / yMax;                      // output scale: the ceiling
        range = (float) (8.0 * xClip);
        table.assign (kTable, 0.0f);
        for (int i = 0; i < kTable; ++i)
            table[(size_t) i] = (float) (K * solve ((double) range * i / (kTable - 1)));
        out.scaleIn = (float) (1.0 / (K * gain0));             // unity gain for small signals
        // the open-loop pair for the frequency-dependent loop (Stage): beyond kStageMax the grid
        // has clamped and the output no longer moves
        out.st.assign (kTable, 0.0f);
        out.gScale = (float) ((kTable - 1) / kStageMax);
        for (int i = 0; i < kTable; ++i) out.st[(size_t) i] = (float) stage (kStageMax * i / (kTable - 1), c);
        out.stMax = out.st[kTable - 1];
        out.A = (float) A;
        out.outScale = (float) K;
        return out;
    }

    // The whole amplifier as a feedback loop with its frequency response, run at the oversampled
    // rate (2026-12-09; owner: with the amp on there should be character that is not distortion,
    // how bass, middle and treble react, as the Lowrey circuit makes them). Until then it was one
    // static curve, the same at every frequency. From the DSO Dwg. 7A:
    //  - voltage amplifier: its plate (220K, with the 12AX7's degenerated rp about 200K) carries
    //    150 pF + 12K to ground: a step from 5.1 kHz down to 88 kHz (-25 dB) in the open loop, so
    //    the feedback has less to correct with in the treble (loop gain ~10 in the middle, ~5 at
    //    10 kHz, ~3 at 20 kHz);
    //  - the .047 coupling capacitors into 150K + the bias divider: 20 Hz;
    //  - the output transformer's primary inductance: not printed; taken as 20 Hz (my estimate:
    //    about 50 H against the 6.6k load and the pentodes' plate resistance; 30 H would give 30 Hz
    //    and a deep bass that breaks up much sooner);
    //  - feedback from the secondary, so all of it is inside the loop.
    // For a small signal the closed loop stays within about 0.5 dB from 25 Hz to 15 kHz (with 4x
    // oversampling; without it the treble comes down a little sooner: -1.2 dB at 15 kHz) and rises
    // a few dB below 10 Hz, as such amps do. But the deep bass and the treble distort earlier and
    // with more harmonics than the middle, because there the feedback is weaker: at 0.7 of the
    // ceiling the 3rd harmonic is about -37 dB at 200 Hz-1 kHz, -24 dB at 33 Hz, -28 dB at 6 kHz.
    // With the output transformer's high-pass after the clipping, a hard-driven low note can poke
    // a little over the static ceiling (the flat top tilts), as on the real amp. The loop is
    // solved exactly each sample (no delay in the feedback): the filters are trapezoidal one-poles,
    // whose present output is a straight line of the input, so the grid g solves
    // g + k * pair (g) = q. The pair is a table with straight lines between its points, and so is
    // g + k * pair (g), which only rises: the segment that holds q is searched from the last sample's,
    // and the answer read off its line. (Until Dec. 23, 2026 it was Newton's method, stopped after 12
    // steps: at the edges of a hard-driven full organ that was too few, and some samples came out
    // wrong, as clicks.)
public: // for EngineTest, which checks the solver
    struct Stage
    {
        using Model = PowerAmp::Model;
        static constexpr double kLagHz = 5100.0, kLeadHz = 88000.0, kCouplingHz = 20.0, kTransformerHz = 20.0;
        const Model* model = nullptr;
        float sag = 0.0f, cSagDown = 1.0f, cSagUp = 1.0f;
        float g1 = 0.0f, g2 = 0.0f, g3 = 0.0f, r = (float) (kLagHz / kLeadHz);
        float s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
        int segment = 0;   // of the pair's table, where the last sample's grid was
        static float tptG (double fc, double fs)
        {
            const double G = std::tan (3.14159265358979 * std::fmin (fc, 0.49 * fs) / fs);
            return (float) (G / (1.0 + G));
        }
        void setRate (double fs)
        {
            cSagDown = tauCoef (0.010, fs); cSagUp = tauCoef (0.200, fs);
            g1 = tptG (kLagHz, fs); g2 = tptG (kCouplingHz, fs); g3 = tptG (kTransformerHz, fs);
        }
        void reset() { sag = 0.0f; s1 = s2 = s3 = 0.0f; segment = 0; }

        // pair (g) for the grid g that solves g + k * pair (g) = q, with the sag's scale sc
        inline float solve (float q, float k, float sc) noexcept
        {
            const float* st = model->st.data();
            const float step = 1.0f / model->gScale, u = std::abs (q) / sc;
            const auto at = [&] (int i) { return (float) i * step + k * st[i]; };
            constexpr int kLast = kTable - 1;
            if (! (u < at (kLast))) return u != u ? 0.0f : std::copysign (sc * model->stMax, q); // past the table the pair is flat; NaN: never an index
            int lo = segment, hi = segment + 1;
            for (int n = 1; lo > 0 && at (lo) > u; n *= 2) { hi = lo; lo = std::max (0, lo - n); }
            for (int n = 1; hi < kLast && at (hi) <= u; n *= 2) { lo = hi; hi = std::min (kLast, hi + n); }
            while (hi - lo > 1)
            {
                const int mid = (lo + hi) / 2;
                if (at (mid) <= u) lo = mid; else hi = mid;
            }
            segment = lo;
            const float h = at (lo), t = (u - h) / (at (hi) - h);
            return std::copysign (sc * (st[lo] + (st[hi] - st[lo]) * t), q);
        }

        inline float operator() (float x) noexcept
        {
            const Model& m = *model;
            const float sc = (1.0f - kSag * sag) * m.headroom;
            const float xr = x * m.scaleIn;
            // the parts of each filter's output fixed by its past
            const float h0 = r + (1.0f - r) * g1, h1 = (1.0f - r) * (1.0f - g1) * s1;
            const float c0 = 1.0f - g2, o0 = 1.0f - g3;
            const float a = c0 * h0 * m.A;
            const float k = a * o0;
            const float q = a * (xr + o0 * s3) + c0 * (h1 - s2);
            const float p = solve (q, k, sc);
            // advance the filters with the solved signals
            const float y = o0 * (p - s3);
            const float u1 = m.A * (xr - y);
            { const float v = (u1 - s1) * g1; const float lp = v + s1; s1 = lp + v; }
            const float w = h0 * u1 + h1;
            { const float v = (w - s2) * g2; const float lp = v + s2; s2 = lp + v; }
            { const float v = (p - s3) * g3; const float lp = v + s3; s3 = lp + v; }

            const float out = y * m.outScale;
            const float e = std::abs (out) * (1.0f / (kCeiling * m.headroom));
            sag += (e - sag) * (e > sag ? cSagDown : cSagUp);
            return out;
        }
    };

private:
    Oversampled<Stage> tubes;
};
} // namespace lowrey::tube
