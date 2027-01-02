#pragma once
// The reeds and strings that the panel has and the MX-1 has not as tabs (owner, 2027-01-02). Where they come from, in the owner's order:
//  1. its own sounds under other buttons, in its service manual:
//     - Cello 16', String 8', Viola 8', String 4': its Symphonic Strings (Dwg. 6 and 9). Cello: one network after the 16' mixer.
//       Viola: a network per half octave on the 8', and the Violina's output beside it. String 4': the Violina.
//     - Accordion: Dwg. 7, from the 16' and the 8' mixer. Guitar: the lower manual's (Dwg. 7). Piano: likewise, after the plugin's keyer.
//     - Saxophone: the Solo Symphonizer's (Dwg. 27). Oboe, Harpsichord, French Horn: the Orchestral Symphonizer's (Dwg. 25).
//  2. adapted from it: English Horn has the Solo Symphonizer's Oboe filter, Trombone 8' the Trombone 16's.
//  3. from another Lowrey: the Trumpet. The MX-1's is a filter that moves with each note, no tab; the H25-4's tab has two fixed ones (Schematic 4).
// The Symphonizers have a pulse or a sawtooth there, with the even harmonics. Here they get the organ's squares with the octaves above,
// as its mixers add them (kMX1Comps in Voicing.h). A filter stands at its own frequencies, so the tone is the original's for the
// pitch that sounds, whatever the footage of its button.
#include "FiltersMX1.h"
#include "SymphonizersH25.h"

namespace lowrey
{
// The strings' networks: the same parts for the same tones in every footage and on both manuals.
struct StringsMX1
{
    enum Row { Viola = 0, ViolaOctave, Violina, kNumRows };   // in the order of the destinations in Voicing.h
    static constexpr int kGroups = 8, kInputs = kNumRows * kGroups;   // a network for each key group of the 8' or 4'

    void prepare (double sr) noexcept
    {
        struct Parts { double c1, chp, rhp, c2, rlo; };   // microfarads, picofarads, K, microfarads, K
        static constexpr Parts kParts[kGroups + 2] = {
            { .022, 500, 150, .033, 10 },   { .01, 500, 150, .022, 10 },    { .0068, 500, 100, .015, 10 }, { .0056, 800, 100, .01, 22 },
            { .0033, 1000, 68, .0068, 33 }, { .0022, 1000, 56, .0047, 39 }, { .0015, 1000, 47, .0033, 47 }, { .001, 1000, 33, .0022, 56 },
            { .0008, 800, 33, .0015, 68 },  { .0005, 500, 33, .0008, 82 } };
        static constexpr int kOfGroup[2][kGroups] = { { 0, 1, 2, 3, 4, 5, 6, 7 }, { 1, 3, 4, 5, 6, 7, 8, 9 } };   // 8', 4'
        for (int r = 0; r < kNumRows; ++r)
            for (int g = 0; g < kGroups; ++g)
            {
                const Parts& p = kParts[kOfGroup[r == Viola ? 0 : 1][g]];
                net[r][g].design (p.c1 * 1e-6, p.chp * 1e-12, p.rhp * 1e3, p.rlo * 1e3, p.c2 * 1e-6, sr, 22.0e3, 4.4e3, 68.0e3);
            }
        // into the 47K of the strings' preamp: Viola 47K and .22; its octave 22K, .0033 to ground, 16K and the same .22; Violina 39K and .1
        out[Viola].setAnalog (0.0, 47e3 * .22e-6, 0.0, 0.0, 47e3 * .22e-6, 1.0, sr);
        out[ViolaOctave].setAnalog (0.0, 0.0, 47.0 / 38.0, 0.0, 22e3 * 16e3 / 38e3 * .0033e-6, 1.0, sr);
        out[Violina].setAnalog (0.0, 47e3 * .1e-6, 0.0, 0.0, 39e3 * .1e-6, 1.0, sr);
        reset();
    }
    void reset() noexcept
    {
        for (auto& r : net) for (auto& n : r) n.reset();
        for (auto& b : out) b.reset();
    }
    float process (const float* in, float silent) noexcept
    {
        double y = 0.0;
        for (int r = 0; r < kNumRows; ++r)
        {
            double sum = 0.0;
            for (int g = 0; g < kGroups; ++g)
            {
                const float x = in[r * kGroups + g];
                auto& n = net[r][g];
                if (std::fabs (x) < silent && n.silent()) { n.reset(); continue; }
                sum += n.process (x);
            }
            if (sum == 0.0 && out[r].silent()) { out[r].reset(); continue; }
            y += out[r].process (sum);
        }
        return (float) y;
    }

private:
    h25::Net3 net[kNumRows][kGroups];
    Biquad out[kNumRows];
};

// The others: a few paths side by side, each up to three sections in a row.
struct PresetsMX1
{
    enum Voice { Cello = 0, Accordion, AccordionTop, Guitar, Harpsichord, Oboe, EnglishHorn, Saxophone, FrenchHorn, Trumpet, kNumVoices };   // as in Voicing.h

    void prepare (double sr) noexcept
    {
        for (auto& v : voice) v = {};
        rate = sr;
        // Cello: .0068 and 150K beside 33K, .033 to ground, 220K; 47K of feedback
        {
            auto p = path (Cello);
            p.add (0.0, 47e3 * .0068e-6, 0.0, 0.0, 150e3 * .0068e-6, 1.0);
            p = path (Cello);
            p.add (0.0, 0.0, 47.0 / 253.0, 0.0, 33e3 * 220e3 / 253e3 * .033e-6, 1.0);
        }
        // Accordion: 22K from the 16', 100K from the 8' mixer, .0033 to ground, 15K, 47K to ground, .015 (the two corners stand a
        // decade apart: taken one by one); and from the 8' mixer 100K, 10K to ground, .0022. 20K of feedback
        {
            auto p = path (Accordion);
            p.add (0.0, 0.0, 47.0 / 80.0, 0.0, 8.2e3 * .0033e-6, 1.0);
            p.add (0.0, 20e3 * .015e-6, 0.0, 0.0, 19.4e3 * .015e-6, 1.0);
            p = path (AccordionTop);
            p.add (0.0, 20e3 / 11.0 * .0022e-6, 0.0, 0.0, 9.1e3 * .0022e-6, 1.0);
        }
        // Guitar: 10K, 22K, 100K to ground, .0047
        path (Guitar).add (0.0, 24.2e3 * .0047e-6, 0.0, 0.0, 24.2e3 * .0047e-6, 1.0);
        // Harpsichord: 750P and 68K beside 33K, .15 to ground, an op-amp low-pass (33K three times, .027, .0015), .15 and 10K
        {
            auto p = path (Harpsichord);
            p.add (0.0, 27e3 * 750e-12, 0.0, 0.0, 68e3 * 750e-12, 1.0);
            p = path (Harpsichord);
            p.lowpass (33e3, .15e-6, 33e3, .027e-6, .0015e-6);
            p.add (0.0, 27e3 * .15e-6, 0.0, 0.0, 10e3 * .15e-6, 1.0);
        }
        // Oboe: two op-amp band-passes, 3.5 kHz (out through 18K) and 1.1 kHz (12K); .068 to ground, 6.8K, .022
        for (const bool high : { true, false })
        {
            auto p = path (Oboe);
            if (high) p.bandpass (5.6e3, 1.2e3, 68e3, .0056e-6, 7.2 / 18.0);
            else      p.bandpass (5.6e3, 910.0, 110e3, .015e-6, 7.2 / 12.0);
            p.out (7.2e3, .068e-6, 6.8e3, .022e-6);
        }
        // English Horn: the Solo Oboe's band-pass, 1.07 kHz; 47K and .0056
        {
            auto p = path (EnglishHorn);
            p.bandpass (30e3, 2.4e3, 100e3, .01e-6, 1.0);
            p.add (0.0, 62e3 * .0056e-6, 0.0, 0.0, 47e3 * .0056e-6, 1.0);
        }
        // Saxophone: two emitter follower low-passes (39K twice) and the bare tone side by side, each out through two resistors and two capacitors
        {
            auto p = path (Saxophone);
            p.follower (39e3, .0082e-6, 330e-12);
            p.out (22e3, .01e-6, 30e3, .0027e-6);
            p = path (Saxophone);
            p.out (20e3, .001e-6, 130e3, .0082e-6);
            p = path (Saxophone);
            p.follower (39e3, .015e-6, .0022e-6);
            p.out (20e3, .015e-6, 24e3, .01e-6);
        }
        // French Horn: 12K, .022 to ground, an op-amp low-pass of 47K, .033 and 250P, then 47K, .033 to ground, 82K; and the same tone by 33K and
        // .0068 (one of the four octaves' capacitors, for them all) into one of 33K, .068 and .0012, then 47K, .0068 to ground, 22K
        {
            auto p = path (FrenchHorn);
            p.lowpass (12e3, .022e-6, 47e3, .033e-6, 250e-12);
            p.add (0.0, 0.0, 27.0 / 129.0, 0.0, 47e3 * 82e3 / 129e3 * .033e-6, 1.0);
            p = path (FrenchHorn);
            const double R = 33e3, tau = R * .0068e-6, C1 = .068e-6, C2 = .0012e-6;
            const auto t = ThirdOrder::factor (tau + 2.0 * R * C2, R * R * C2 * (C1 + .0068e-6) + 2.0 * R * C2 * tau, tau * R * R * C1 * C2);
            p.add (0.0, tau, 0.0, 0.0, 1.0 / t.realPole, 1.0);
            p.pair (t);
            p.add (0.0, 0.0, -27.0 / 69.0, 0.0, 47e3 * 22e3 / 69e3 * .0068e-6, 1.0);
        }
        // Trumpet (H25-4, Schematic 4): a band-pass at 2.0 kHz round an amplifier of 1 + 68/22 (out through 22K) and one at .94 kHz, turned over (33K);
        // .0068 to ground, .068
        {
            const double R = 68e3, C = .0012e-6, tp = 130e3 * C, K = 1.0 + 68.0 / 22.0;
            auto p = path (Trumpet);
            p.add (0.0, 13.2 / 22.0 * K * tp, 0.0, R * C * tp, 4.0 * tp + R * C - K * tp, 2.0);
            p.out (13.2e3, .0068e-6, 0.0, .068e-6);
            p = path (Trumpet);
            const double r1 = 15e3, r2 = 1.8e3, r3 = 120e3, c1 = .0022e-6, c2 = .068e-6;   // c1 back from the output, c2 to the amplifier
            p.add (0.0, -13.2 / 33.0 / (r1 * c1), 0.0, 1.0, (c1 + c2) / (r3 * c1 * c2), (1.0 / r1 + 1.0 / r2) / (r3 * c1 * c2));
            p.out (13.2e3, .0068e-6, 0.0, .068e-6);
        }
    }
    void reset() noexcept { for (auto& v : voice) for (auto& p : v.paths) for (auto& s : p.section) s.reset(); }

    // in: one input per voice
    float process (const float* in, float silent) noexcept
    {
        double y = 0.0;
        for (int i = 0; i < kNumVoices; ++i)
        {
            auto& v = voice[i];
            if (std::fabs (in[i]) < silent)
            {
                bool rest = true;
                for (int p = 0; p < v.count; ++p) for (int s = 0; s < v.paths[p].count; ++s) rest = rest && v.paths[p].section[s].silent();
                if (rest) { for (int p = 0; p < v.count; ++p) for (auto& s : v.paths[p].section) s.reset(); continue; }
            }
            for (int p = 0; p < v.count; ++p)
            {
                double x = in[i];
                for (int s = 0; s < v.paths[p].count; ++s) x = v.paths[p].section[s].process (x);
                y += x;
            }
        }
        return (float) y;
    }

private:
    struct Path { Biquad section[3]; int count = 0; };
    struct Parallel { Path paths[3]; int count = 0; } voice[kNumVoices];
    double rate = 48000.0;

    struct Builder
    {
        Path* p; double sr;
        void add (double B2, double B1, double B0, double A2, double A1, double A0) noexcept { p->section[p->count++].setAnalog (B2, B1, B0, A2, A1, A0, sr); }
        // r1 in, r2 to ground, r3 back, two equal capacitors
        void bandpass (double r1, double r2, double r3, double c, double mix) noexcept { add (0.0, mix / (r1 * c), 0.0, 1.0, 2.0 / (r3 * c), (1.0 / r1 + 1.0 / r2) / (r3 * c * c)); }
        void pair (const ThirdOrder& t) noexcept { add (0.0, 0.0, 1.0, 1.0 / (t.pairPole * t.pairPole), 1.0 / (t.q * t.pairPole), 1.0); }
        // r1, c0 to ground, then three equal resistors round an op-amp, c1 to ground, c2 back; it turns the wave over
        void lowpass (double r1, double c0, double r, double c1, double c2) noexcept
        {
            const double k = r1 / r, dc = 1.0 + k, t0 = r1 * c0, t1 = r * c1, t2 = r * c2;
            const auto t = ThirdOrder::factor ((t2 * (3.0 * dc - k) + t0) / dc, t1 * t2 + 3.0 * t0 * t2 / dc, t0 * t1 * t2 / dc);
            add (0.0, 0.0, -1.0 / dc, 0.0, 1.0 / t.realPole, 1.0);
            pair (t);
        }
        // two equal resistors into an emitter follower, c1 back from it, c2 to ground
        void follower (double r, double c1, double c2) noexcept { add (0.0, 0.0, 1.0, r * r * c1 * c2, 2.0 * r * c2, 1.0); }
        // ra, cn to ground, rb and cc into a preamp of 62K (the Solo Symphonizer's)
        void out (double ra, double cn, double rb, double cc) noexcept { add (0.0, 62e3 * cc, 0.0, ra * rb * cn * cc, (ra + rb) * cc + ra * cn, 1.0); }
    };
    Builder path (Voice v) noexcept { return { &voice[v].paths[voice[v].count++], rate }; }
};

// The Piano's filter (Dwg. 7, lower manual): 22K, .012 to ground, 47K, .047 back from the follower, 47K, 270P to ground; 33K, 47K to ground, .022.
struct PianoFilterMX1
{
    void prepare (double sr) noexcept
    {
        const auto t = ThirdOrder::of (22e3, .012e-6, 47e3, .047e-6, 47e3, 270e-12);
        s[0].setAnalog (0.0, 0.0, 1.0, 0.0, 1.0 / t.realPole, 1.0, sr);
        s[1].setAnalog (0.0, 0.0, 1.0, 1.0 / (t.pairPole * t.pairPole), 1.0 / (t.q * t.pairPole), 1.0, sr);
        s[2].setAnalog (0.0, 19.4e3 * .022e-6, 0.0, 0.0, 19.4e3 * .022e-6, 1.0, sr);
    }
    void reset() noexcept { for (auto& b : s) b.reset(); }
    bool silent() const noexcept { return s[0].silent() && s[1].silent() && s[2].silent(); }
    double process (double x) noexcept { return s[2].process (s[1].process (s[0].process (x))); }
    Biquad s[3];
};
} // namespace lowrey
