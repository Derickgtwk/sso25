#pragma once
// The filters of the Lowrey MX-1 (model D-600, 1980), from its service manual (owner, 2027-01-02).
//
// Its generator gives plain square waves (ToneGenerator.h), and every voice is made by active filters: one transistor or op-amp
// each, fixed, with no switching of parts.
//  - Flutes (Dwg. 4 and 8): seven for each footage, one for a range of keys. All have the same circuit: 4.4K of source, 20K, C1 to
//    ground, 47K, C2 back to the emitter, 47K, C3 to ground, an emitter follower (a third-order Sallen-Key low-pass), then C4 into 68K.
//    The charts print the four capacitors of each. Third harmonic 30 to 44 dB down: close to a sine.
//  - Diapason 8' (Dwg. 8): the same circuit behind a mixer of 8' (27K) and 4' (47K).
//  - Reeds (Dwg. 7): one filter for the whole keyboard, after a mixer that adds the octaves above (kMX1Comps in Voicing.h).
#include <cmath>
#include <tuple>
#include "Filters.h"

namespace lowrey
{
struct PartsMX1 { double c1, c2, c3, c4; };   // microfarads; C3 in picofarads

inline constexpr int kNumFluteFiltersMX1 = 32, kNumDiapasonFiltersMX1 = 8;
inline constexpr PartsMX1 kFluteFiltersMX1[kNumFluteFiltersMX1] = {
    { .082, .33, 1800, .12 },    { .056, .22, 1200, .1 },     { .056, .22, 1200, .068 },   { .039, .18, 1000, .068 },
    { .039, .18, 1000, .047 },   { .033, .12, 680, .047 },    { .033, .12, 680, .033 },    { .027, .12, 620, .047 },
    { .022, .082, 470, .033 },   { .022, .082, 470, .022 },   { .015, .056, 330, .027 },   { .015, .056, 330, .022 },
    { .015, .056, 330, .018 },   { .015, .056, 330, .015 },   { .01, .039, 270, .01 },     { .01, .039, 240, .015 },
    { .01, .039, 240, .012 },    { .01, .039, 220, .012 },    { .01, .039, 220, .01 },     { .0082, .027, 160, .0082 },
    { .0068, .027, 160, .0082 }, { .0056, .022, 120, .0082 }, { .0056, .022, 120, .0056 }, { .0047, .018, 120, .0056 },
    { .0039, .015, 82, .0039 },  { .0033, .015, 82, .0039 },  { .0033, .012, 68, .0039 },  { .0027, .01, 56, .0027 },
    { .0018, .0068, 39, .0022 }, { .0015, .0068, 39, .0018 }, { .0012, .0047, 33, .0015 }, { .0012, .0047, 33, .0015 } };
inline constexpr PartsMX1 kDiapasonFiltersMX1[kNumDiapasonFiltersMX1] = {
    { .033, .12, 680, .1 },     { .022, .082, 470, .047 },  { .015, .056, 330, .033 }, { .01, .039, 240, .022 },
    { .0082, .027, 160, .015 }, { .0056, .022, 120, .012 }, { .0039, .015, 82, .0082 }, { .0039, .015, 82, .0082 } };   // the last range goes on to the top

// Where a flute filter stands in the list; -1: not there.
struct FluteFilterMX1 { int index; };
constexpr FluteFilterMX1 fluteFilterMX1 (double c1, double c2, double c3, double c4) noexcept
{
    for (int i = 0; i < kNumFluteFiltersMX1; ++i)
    {
        const auto& p = kFluteFiltersMX1[i];
        if (p.c1 == c1 && p.c2 == c2 && p.c3 == c3 && p.c4 == c4) return { i };
    }
    return { -1 };
}

// The denominator 1 + a1 s + a2 s^2 + a3 s^3 of R1, C1, R2, C2 (to the follower's output), R3, C3, as a real pole and a pair.
struct ThirdOrder
{
    double realPole = 0.0, pairPole = 0.0, q = 0.5;   // rad/s
    // c1Back: C1 goes to the follower's output too (the Cornet's). Its pair then is nearly undamped, and what the follower falls short
    // of an ideal one counts: 'load' is its input resistance, 'gain' its own.
    static ThirdOrder of (double r1, double c1, double r2, double c2, double r3, double c3, bool c1Back = false, double load = 1.0e12, double gain = 1.0) noexcept
    {
        // from the base backwards, with 1 V on it: the voltage at each node and the current into it, as polynomials in s
        struct Poly { double c[4] {}; };
        auto step = [] (const Poly& v, const Poly& i, double r) { Poly o; for (int k = 0; k < 4; ++k) o.c[k] = v.c[k] + r * i.c[k]; return o; };
        auto charge = [] (const Poly& i, const Poly& v, double c, double other) { Poly o = i; o.c[1] -= c * other; for (int k = 0; k < 3; ++k) o.c[k + 1] += c * v.c[k]; return o; };
        Poly v3, i3;
        v3.c[0] = 1.0; i3.c[0] = 1.0 / load; i3.c[1] = c3;
        const Poly v2 = step (v3, i3, r3), i2 = charge (i3, v2, c2, gain);
        const Poly v1 = step (v2, i2, r2), i1 = charge (i2, v1, c1, c1Back ? gain : 0.0);
        const Poly in = step (v1, i1, r1);
        return factor (in.c[1] / in.c[0], in.c[2] / in.c[0], in.c[3] / in.c[0]);
    }
    static ThirdOrder factor (double a1, double a2, double a3) noexcept
    {
        // the real root, s = -p: 1 - a1 p + a2 p^2 - a3 p^3 falls from 1 through zero
        double lo = 0.0, hi = 1.0 / a1;
        auto at = [&] (double p) { return 1.0 + p * (-a1 + p * (a2 - p * a3)); };
        while (at (hi) > 0.0) hi *= 2.0;
        for (int i = 0; i < 200; ++i) { const double mid = 0.5 * (lo + hi); (at (mid) > 0.0 ? lo : hi) = mid; }
        ThirdOrder t;
        t.realPole = 0.5 * (lo + hi);
        const double w2 = 1.0 / (a3 * t.realPole), b1 = a1 - 1.0 / t.realPole;   // what is left: 1 + b1 s + s^2 / w2
        t.pairPole = std::sqrt (w2);
        t.q = 1.0 / (b1 * t.pairPole);
        return t;
    }
};

// N of the flutes' filters side by side, four at a time.
template <int N>
struct FluteBankMX1
{
    static_assert (N % 4 == 0, "four at a time");
    void prepare (const PartsMX1* parts, double source, double sampleRate) noexcept
    {
        for (int i = 0; i < N; ++i) set (i, parts[i], source, sampleRate);
        reset();
    }
    void set (int i, const PartsMX1& p, double source, double sr) noexcept
    {
        const auto t = ThirdOrder::of (20.0e3 + source, p.c1 * 1e-6, 47.0e3, p.c2 * 1e-6, 47.0e3, p.c3 * 1e-12);
        pair.set (i, t.pairPole / kTwoPi, t.q, sr);
        lpG[i] = trapezoid (t.realPole, sr);
        hpG[i] = trapezoid (1.0 / (68.0e3 * p.c4 * 1e-6), sr);
    }
    void reset() noexcept
    {
        pair.reset();
        for (int i = 0; i < N; ++i) lpZ[i] = hpZ[i] = 0.0f;
    }

    // the sum of them all. One whose input is below 'silent' and that has rung out rests at exactly zero.
    float process (const float* in, float silent) noexcept
    {
        float y = 0.0f;
        for (int i = 0; i < N; i += 4)
        {
            const Four x = Four::load (in + i), z1 = Four::load (lpZ + i), z2 = Four::load (hpZ + i);
            const Four s1 = Four::load (pair.ic1 + i), s2 = Four::load (pair.ic2 + i);
            const Four rest = (x.magnitude() < Four::all (silent))
                            & (z1.magnitude() + z2.magnitude() + (s1.magnitude() + s2.magnitude()) < Four::all (1.0e-7f));
            if (rest.everywhere())
            {
                const Four zero = Four::all (0.0f);
                zero.store (lpZ + i); zero.store (hpZ + i); zero.store (pair.ic1 + i); zero.store (pair.ic2 + i);
                continue;
            }
            Four v = (x - z1) * Four::load (lpG + i);      // the real pole
            const Four a = v + z1;
            (a + v).zeroWhere (rest).store (lpZ + i);
            const Four A2 = Four::load (pair.a2 + i), v3 = a - s2;   // the pair: SVFBank's step
            const Four v1 = Four::load (pair.a1 + i) * s1 + A2 * v3, low = s2 + A2 * s1 + Four::load (pair.a3 + i) * v3;
            (Four::all (2.0f) * v1 - s1).zeroWhere (rest).store (pair.ic1 + i);
            (Four::all (2.0f) * low - s2).zeroWhere (rest).store (pair.ic2 + i);
            v = (low - z2) * Four::load (hpG + i);         // C4 into 68K
            const Four bass = v + z2;
            (bass + v).zeroWhere (rest).store (hpZ + i);
            float o[4];
            (low - bass).zeroWhere (rest).store (o);
            y = y + o[0] + o[1] + o[2] + o[3];
        }
        return y;
    }

private:
    static constexpr double kTwoPi = 6.283185307179586;
    static float trapezoid (double w, double sr) noexcept
    {
        const double g = std::tan (std::fmin (w / (2.0 * sr), 1.45));
        return (float) (g / (1.0 + g));
    }
    SVFBank<N> pair;
    float lpG[N] {}, lpZ[N] {}, hpG[N] {}, hpZ[N] {};
};

// The reeds of Dwg. 7 and 8. The Clarinet and the Cornet are 16' stops there, on the Swell. The 8' tabs of those names have theirs
// an octave up, the same wave for a note an octave higher.
struct ReedsMX1
{
    enum Voice { Trombone = 0, Cornet, Clarinet, Kinura, VoxHumana, Cornet16, Clarinet16, kNumVoices };   // in the order of the destinations in Voicing.h

    void prepare (double sr) noexcept
    {
        auto lowpass3 = [sr] (Biquad* b, const ThirdOrder& t)
        {
            b[0].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0 / t.realPole, 1.0, sr);
            b[1].setAnalog (0.0, 0.0, 1.0, 1.0 / (t.pairPole * t.pairPole), 1.0 / (t.q * t.pairPole), 1.0, sr);
        };
        auto corner = [] (double ohms, double farads) { return ohms * farads; };
        // Trombone: 47K, .001 to ground, 39K, .033 to the emitter, 39K, 750P to ground; out through .22
        lowpass3 (section[Trombone], ThirdOrder::of (47e3, .001e-6, 39e3, .033e-6, 39e3, 750e-12));
        section[Trombone][2].setAnalog (0.0, corner (24.2e3, .22e-6), 0.0, 0.0, corner (24.2e3, .22e-6), 1.0, sr);
        for (const auto [cornet, clarinet, octave] : { std::tuple { Cornet, Clarinet, 2.0 }, std::tuple { Cornet16, Clarinet16, 1.0 } })
        {
            // Cornet: 39K, .022 to the emitter, 39K, 800P to the emitter, 39K, 150P to ground; 20K and .039 into 2.2K
            lowpass3 (section[cornet], ThirdOrder::of (39e3, .022e-6 / octave, 39e3, 800e-12 / octave, 39e3, 150e-12 / octave, true, 1.4e6, .997));
            section[cornet][2].setAnalog (0.0, corner (22.2e3, .039e-6 / octave), 0.0, 0.0, corner (22.2e3, .039e-6 / octave), 1.0, sr);
            // Clarinet: 3.9K, 560P to ground, 39K, .012 to the emitter, 39K, 360P to ground; 6.8K and .01 to ground
            lowpass3 (section[clarinet], ThirdOrder::of (3.9e3, 560e-12 / octave, 39e3, .012e-6 / octave, 39e3, 360e-12 / octave));
            section[clarinet][2].setAnalog (0.0, 0.0, 1.0, 0.0, corner (6.8e3, .01e-6 / octave), 1.0, sr);
        }
        // Kinura: .001, 680 ohm to the emitter, .015, 330K to ground (a high-pass that peaks at 2.7 kHz); .01 into 24.2K
        {
            const double r1 = 680.0, r2 = 330e3, c1 = .001e-6, c2 = .015e-6, a = r1 * r2 * c1 * c2;
            section[Kinura][0].setAnalog (a, 0.0, 0.0, a, r1 * (c1 + c2), 1.0, sr);
            section[Kinura][1].setAnalog (0.0, corner (24.2e3, .01e-6), 0.0, 0.0, corner (24.2e3, .01e-6), 1.0, sr);
        }
        // Vox Humana: two op-amp band-passes side by side, 1.0 kHz (22K out) and 2.4 kHz (18K out)
        auto bandpass = [sr] (Biquad& b, double r1, double r2, double r3, double c, double mix)
        {
            const double w2 = (1.0 / r1 + 1.0 / r2) / (r3 * c * c);
            b.setAnalog (0.0, mix / (r1 * c), 0.0, 1.0, 2.0 / (r3 * c), w2, sr);
        };
        bandpass (section[VoxHumana][0], 22e3, 510.0, 220e3, .015e-6, 1.0);
        bandpass (section[VoxHumana][1], 22e3, 560.0, 180e3, .0068e-6, 22.0 / 18.0);
        reset();
    }
    void reset() noexcept { for (auto& v : section) for (auto& b : v) b.reset(); }

    // in: one input per voice
    float process (const float* in, float silent) noexcept
    {
        double y = 0.0;
        for (int v = 0; v < kNumVoices; ++v)
        {
            auto& s = section[v];
            if (std::fabs (in[v]) < silent && s[0].silent() && s[1].silent() && s[2].silent()) { for (auto& b : s) b.reset(); continue; }
            const double x = in[v];
            if (v == VoxHumana) y += s[0].process (x) + s[1].process (x);
            else if (v == Kinura) y += s[1].process (s[0].process (x));
            else y += s[2].process (s[1].process (s[0].process (x)));
        }
        return (float) y;
    }

private:
    Biquad section[kNumVoices][3];
};
} // namespace lowrey
