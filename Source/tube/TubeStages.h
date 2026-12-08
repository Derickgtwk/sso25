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
//  - the nonlinear parts run oversampled: 4x at 44.1/48 kHz by default, Off/2x/8x/16x in the
//    right-click menu (less at higher host rates): the harmonics the clipping makes above the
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
// 8x, 16x; 4x by default) for 44.1/48 kHz; at higher host rates it comes down in proportion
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

// A tube stage (its curve and state) run through an Oversampler, whose factor can change while
// audio runs: the stage starts on a second lane at the new factor, with the state of the first,
// and the two crossfade over 10 ms (the new lane's filters settle within that), so the switch
// does not click. Nothing is allocated.
template <typename Stage>
class Oversampled
{
public:
    void prepare (double sampleRate, int factorAt48k)
    {
        sr = sampleRate;
        fadeLen = (int) (0.010 * sr);
        lane[0].os.prepare (sr, factorAt48k);
        lane[0].st.setRate (lane[0].os.rate (sr));
        lane[0].st.reset();
        active = 0; fade = 0; factor = pending = factorAt48k;
    }
    void reset() { for (auto& l : lane) { l.os.reset(); l.st.reset(); } fade = 0; }

    // audio thread: change the factor (a change asked during a crossfade waits for its end)
    void setFactor (int factorAt48k) noexcept { pending = factorAt48k; }

    inline float process (float x) noexcept
    {
        if (fade == 0 && pending != factor)
        {
            if (Oversampler::factorFor (pending, sr) == lane[active].os.os) factor = pending;   // same rate here
            else
            {
                auto& from = lane[active];
                auto& to = lane[1 - active];
                to.os.prepare (sr, pending);
                to.st = from.st;
                to.st.setRate (to.os.rate (sr));
                factor = pending;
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

    const Stage& stage() const noexcept { return lane[active].st; }
    int rateFactor() const noexcept { return lane[active].os.os; }

private:
    struct Lane { Oversampler os; Stage st; };
    Lane lane[2];
    double sr = 48000.0;
    int active = 0, fade = 0, fadeLen = 480, factor = 4, pending = 4;
};

inline constexpr int kDefaultAmpOversampling = 4;

// A triode for the pre-amp stage. Today only the 12AX7 of the organ; the stage takes any model
// (owner's idea, 2026-12-08: choosing the tube of this single stage), so another triode is a new
// entry here and nothing else in the DSP changes.
struct TriodeModel
{
    const char* name;
    float gain;   // where in its curve the plugin's 1.0 sits (more gain: distorts earlier)
    float bias;   // asymmetry: grid-current side harder than the cut-off side (2nd harmonic)
};
inline constexpr TriodeModel kTriode12AX7 { "12AX7", 0.8f, 0.1f };

// The manuals' pre-amps: V72A (upper) and V77A (lower), each half a 12AX7 (Festival p. 318; type
// from the Heritage Dwg. 7A, V53A/V59A there), right after the tone filters, 100K plate load and no
// local feedback: of the tubes between the generator and the power amp, the only ones that can be
// pushed into distortion (the switching pre-amp after them, V68, has 680K from plate to grid
// against 470K in: gain ~1.4 and very linear). The organ has two, one per manual; the plugin runs
// one on the sum of the manuals (owner, 2026-12-08: no stage per manual, keep it light). Pedal
// does not go through them (it enters at the switching pre-amp). Drive is gain at their grid.
// Curve: tanh with a small offset (the grid-current side harder than the cut-off side: some 2nd
// harmonic), then the coupling capacitor (.01 into 470K, but the asymmetry's DC is what matters:
// 8 Hz). Unity gain for small signals, in the plugin's scale.
class ManualPreamp
{
public:
    void prepare (double sr, int factorAt48k = kDefaultAmpOversampling) { tube.prepare (sr, factorAt48k); }
    void reset() { tube.reset(); }
    void setOversampling (int factorAt48k) noexcept { tube.setFactor (factorAt48k); }
    inline float process (float x) noexcept { return tube.process (x); }

    // the static curve (unity slope at rest, no coupling capacitor), for tests
    static float curve (float u, const TriodeModel& m = kTriode12AX7) noexcept
    {
        const float t = std::tanh (m.bias);
        return (std::tanh (u + m.bias) - t) / (1.0f - t * t);
    }

private:
    struct Stage
    {
        const TriodeModel* model = &kTriode12AX7;
        OnePole coupling;
        void setRate (double fs) { const float z = coupling.z; coupling.setLP (8.0, fs); coupling.z = z; }
        void reset() { coupling.reset(); }
        inline float operator() (float u) noexcept { return coupling.hp (curve (u * model->gain, *model)) * (1.0f / model->gain); }
    };
    Oversampled<Stage> tube;
};

class PowerAmp
{
public:
    static constexpr double kCutoff    = 0.26;  // tube cut-off below the bias point, in units of the bias (-24 V vs -19 V)
    static constexpr double kGridKnee  = 0.3;   // grid current starts loading the driver here (1 = 0 V)
    static constexpr double kGridWidth = 0.7;   // ...and has clamped the grid by about knee + width
    static constexpr double kFeedback  = 10.0;  // loop gain A*beta*f'(0): ~21 dB of feedback (DSO Dwg. 7A)
    static constexpr float  kCeiling   = 1.0f / 1.3f;
    static constexpr float  kSag       = 0.08f;

    void prepare (double sr, int factorAt48k = kDefaultAmpOversampling) { (void) shared(); tubes.prepare (sr, factorAt48k); }
    void reset() { tubes.reset(); }
    void setOversampling (int factorAt48k) noexcept { tubes.setFactor (factorAt48k); }

    // one sample through the amp, oversampled (input and output in the plugin's own scale)
    inline float process (float x) noexcept { return tubes.process (x); }

    // the static curve (no sag), for tests
    static float curve (float x) noexcept
    {
        const Table& t0 = shared();
        const auto& table = t0.v;
        const float p = x * t0.scaleIn;
        const float a = std::abs (p);
        if (a >= t0.range) return std::copysign (table.back(), x);
        const float f = a * (float) (kTable - 1) / t0.range;
        const int i = (int) f;
        const float t = f - (float) i;
        const float v = table[(size_t) i] + (table[(size_t) i + 1] - table[(size_t) i]) * t;
        return std::copysign (v, x);
    }

private:
    static constexpr int kTable = 4096;

    // grid swing g -> output of the push-pull pair (open loop, raw units)
    static double grid (double g)
    {
        if (g <= kGridKnee) return g;
        return kGridKnee + kGridWidth * std::tanh ((g - kGridKnee) / kGridWidth);
    }
    static double tube (double g) { const double v = grid (g) + kCutoff; return v > 0.0 ? v * std::sqrt (v) : 0.0; }
    static double stage (double g) { return tube (g) - tube (-g); }

    struct Table { std::vector<float> v; float range = 1.0f, scaleIn = 1.0f; };

    // the same curve for every instance: built once (about 5 ms), on first use
    static const Table& shared()
    {
        static const Table t = build();
        return t;
    }

    static Table build()
    {
        Table out;
        auto& table = out.v;
        float& range = out.range;
        const double slope = 3.0 * std::sqrt (kCutoff);        // stage'(0)
        const double A = kFeedback / slope;                    // with beta = 1
        const double yMax = stage (50.0);
        // closed loop: y = stage (A (x - y)); y rises with x, find it by bisection
        auto solve = [&] (double x)
        {
            double lo = 0.0, hi = yMax;
            for (int it = 0; it < 60; ++it)
            {
                const double m = 0.5 * (lo + hi);
                if (m - stage (A * (x - m)) < 0.0) lo = m; else hi = m;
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
        return out;
    }

    // the push-pull pair with the supply sag (at the oversampled rate)
    struct Stage
    {
        float sag = 0.0f, cSagDown = 1.0f, cSagUp = 1.0f;
        void setRate (double fs) { cSagDown = tauCoef (0.010, fs); cSagUp = tauCoef (0.200, fs); }
        void reset() { sag = 0.0f; }
        inline float operator() (float v) noexcept
        {
            const float s = 1.0f - kSag * sag;
            const float y = s * curve (v / s);
            const float e = std::abs (y) * (1.0f / kCeiling);
            sag += (e - sag) * (e > sag ? cSagDown : cSagUp);
            return y;
        }
    };
    Oversampled<Stage> tubes;
};
} // namespace lowrey::tube
