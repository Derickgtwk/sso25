#pragma once
// The Leslie "Rotosonic" drum (owner, 2026-12-26): the loudspeaker itself turns, inside a closed wooden drum, and
// plays through a tall slot in the drum's wall. It is the Leslie of Lowrey's Lincolnwood Deluxe (TSO-25), whose label
// reads "Tremolo Unit Model 14L-2S" (photos of a real one from the owner, 2026-12-28).
// The Festival's rotor is the other kind: a still speaker firing into a turning baffle (LeslieEngine).
//
// Where the numbers come from:
//  - written on the tag of a real drum (RD-6903, a photo from the owner): a 6x9" Jensen, the drum 14" across and 10" tall;
//  - read off that photo: the slot, about 2.6" wide over the drum's whole height; plywood, no foam;
//  - printed on the 14L-2S's label: the belt takes the drum from fast to slow, or from slow to fast, in about 7 seconds;
//  - estimated: the speaker's curve (LeslieSpeakers.h). No published data was found.
//
// What the turn does is computed, not drawn by ear: the sound of a strip vibrating in a rigid cylinder (Morse,
// "Vibration and Sound"), at the microphone's true distance, for every degree. The drum's shadow, the treble lost
// round the back and the Doppler all come out of that one sum. It treats the slot as endlessly tall; the way round the
// drum loses a little more here to make up for its real height.
//
// The foam rotors (FoamRotor.h) use the same sum with their own drum and mouth; a little of the sound also goes through
// their light wall, in every direction.
//
// Real time: the ways out of the console (LeslieEngine::kPaths) are summed into one filter per microphone, made anew
// every kStepTime for where the slot is about to be, and the output glides from one filter to the next. From 88.2 kHz up
// the filters keep the taps of 44.1 or 48 kHz, that many samples apart (kTopHz is as far as they go anyway).

#include "LeslieFilters.h"
#include <algorithm>
#include <complex>
#include <cstdint>
#include <memory>
#include <vector>

namespace lowrey::leslie
{
class Rotosonic
{
public:
    static constexpr double kRadius    = 7.0 * 0.0254;   // m, half of 14"
    static constexpr double kSlotWidth = 2.6 * 0.0254;   // m
    static constexpr double kRunUpTau   = 7.0 / 3.0;   // s: about 7 s either way (the label), three time constants
    static constexpr double kRunDownTau = 7.0 / 3.0;

    // the drum: its radius and its mouth's width (m); the weight of its wall (kg/m2), 0: wood, which lets nothing through
    struct Drum { double radius = kRadius, mouth = kSlotWidth, wall = 0.0; };
    Rotosonic() = default;
    explicit Rotosonic (Drum d) : drum (d) {}

    // one way out of the console: its direction, extra travel (s), level and what the wall leaves of the treble
    struct Way { double dir, extra; float gain; double wallHz; };

    // allocates. 'nearest': the delay of the slot's closest pass, s
    void prepare (double sampleRate, double micDistance, double nearest, const std::vector<Way>& ways, double micAngle)
    {
        if (sampleRate != full)
        {
            full = sampleRate;
            apart = std::max (1, (int) (sampleRate / 44100.0));
            sr = sampleRate / apart;
            makeTables (micDistance, ways);
        }
        const double kPre = kPreTime * sr;
        length = taps;
        offsets.clear();
        for (auto& w : ways)
        {
            const int o = (int) std::lround (std::max (0.0, (nearest + w.extra) * sr - kPre));
            offsets.push_back (o);
            length = std::max (length, o + taps);
        }
        for (int m = 0; m < 2; ++m)
        {
            turn[m].clear();
            for (auto& w : ways) turn[m].push_back ((m == 0 ? -micAngle : micAngle) - w.dir);
            now[m].assign ((size_t) length, 0.0f);
            change[m].assign ((size_t) length, 0.0f);
            next[m].assign ((size_t) length, 0.0f);
        }
        line.assign ((size_t) (2 * length * apart), 0.0f);
        step = std::max (8, (int) std::lround (kStepTime * full));
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        pos = 0; row = 0; count = 0; started = false;
    }
    // two speakers back to back in the drum, with a slot each, playing the same sound (the Leslie 103's lower drum)
    void setTwin (bool on) noexcept { twin = on; }
    void rest() noexcept { started = false; }   // not played for now: starts from where the drum is when it plays again

    // newest first, written twice so that a read never wraps; one row for each of the samples between two taps
    void push (float x) noexcept
    {
        if (++row == apart) { row = 0; pos = pos == 0 ? length - 1 : pos - 1; }
        float* to = line.data() + 2 * length * row + pos;
        to[0] = to[length] = x;
    }

    // after push(): what the two microphones hear. 'angle': the slot's now (rad, 0 = the grille); 'perSample': its speed
    void process (double angle, double perSample, float* out) noexcept
    {
        if (! started) { filters (angle); for (int m = 0; m < 2; ++m) now[m].swap (next[m]); count = 0; started = true; }
        if (count == 0)
        {
            filters (angle + perSample * step);
            const float s = 1.0f / (float) step;
            for (int m = 0; m < 2; ++m)
                for (int i = 0; i < length; ++i) change[m][(size_t) i] = (next[m][(size_t) i] - now[m][(size_t) i]) * s;
        }
        const float* x = line.data() + 2 * length * row + pos;
        for (int m = 0; m < 2; ++m) out[m] = dot (now[m].data(), x) + (float) count * dot (change[m].data(), x);
        if (++count == step) { count = 0; for (int m = 0; m < 2; ++m) now[m].swap (next[m]); }
    }

private:
    using C = std::complex<double>;
    static constexpr double kPi = 3.14159265358979323846, kSound = 343.0;
    static constexpr int kHalfTurn = 180;             // table rows from facing the microphone to facing away
    static constexpr double kPreTime = 8.0 / 48000.0, kTapsTime = 160.0 / 48000.0, kStepTime = 16.0 / 48000.0;
    static constexpr double kGridHz = 93.75, kTopHz = 21000.0, kFadeHz = 17000.0;

    // Bessel functions of the first and second kind, orders 0..M, as J + iY (not every standard library has them)
    static std::vector<C> hankel (int M, double x)
    {
        const int top = 2 * ((std::max (M, (int) x) + 30 + (int) std::sqrt (40.0 * std::max ((double) M, x))) / 2);
        std::vector<double> j ((size_t) top + 2, 0.0);
        j[(size_t) top] = 1.0e-200;
        double sum = 0.0;   // J0 + 2 (J2 + J4 + ...) = 1
        for (int n = top; n > 0; --n)
        {
            j[(size_t) n - 1] = 2.0 * n / x * j[(size_t) n] - j[(size_t) n + 1];
            if (std::abs (j[(size_t) n - 1]) > 1.0e100) for (int i = n - 1; i <= top; ++i) j[(size_t) i] *= 1.0e-200;
        }
        for (int n = 2; n <= top; n += 2) sum += 2.0 * j[(size_t) n];
        sum += j[0];
        for (auto& v : j) v /= sum;
        const double lg = std::log (0.5 * x) + 0.57721566490153286;
        double y0 = 2.0 / kPi * lg * j[0], y1 = -2.0 / (kPi * x) * j[0] + 2.0 / kPi * lg * j[1];   // Y1 = -Y0'
        for (int k = 1; 2 * k + 1 <= top; ++k)
        {
            const double s = (k & 1) ? -1.0 : 1.0;
            y0 -= 4.0 / kPi * s * j[(size_t) (2 * k)] / k;
            y1 += 2.0 / kPi * s * (j[(size_t) (2 * k - 1)] - j[(size_t) (2 * k + 1)]) / k;
        }
        std::vector<C> h ((size_t) M + 1);
        for (int n = 0; n <= M; ++n)
        {
            h[(size_t) n] = { j[(size_t) n], y0 };
            const double y2 = 2.0 * (n + 1) / x * y1 - y0;
            y0 = y1; y1 = y2;
        }
        return h;
    }

    void makeTables (double D, const std::vector<Way>& ways)
    {
        taps = (int) std::lround (kTapsTime * sr);
        const double a = drum.radius, d0 = D - a, half = std::asin (0.5 * drum.mouth / a), lit = std::acos (a / D);
        const int bins = (int) (std::min (kTopHz, 0.49 * sr) / kGridHz);
        // the sum's terms at each frequency: relative to the same strip without a drum, straight in front
        std::vector<std::vector<C>> terms ((size_t) bins + 1);
        for (int b = 1; b <= bins; ++b)
        {
            const double k = 2.0 * kPi * b * kGridHz / kSound, ka = k * a;
            const int M = (int) (ka + 8.0 + 3.0 * std::cbrt (ka));
            const auto atDrum = hankel (M, ka), atMic = hankel (M, k * D);
            const C f = C (0.0, 2.0 / (kPi * ka)) / hankel (0, k * d0)[0];
            for (int m = 0; m <= M; ++m)
            {
                const C slope = m == 0 ? -atDrum[1] : atDrum[(size_t) m - 1] - (double) m / ka * atDrum[(size_t) m];
                terms[(size_t) b].push_back (f * (m == 0 ? 1.0 : 2.0 * std::sin (m * half) / (m * half)) * atMic[(size_t) m] / slope);
            }
        }
        const size_t rows = (size_t) kHalfTurn + 1;
        std::vector<float> plain (rows * (size_t) taps);
        std::vector<double> cosines (200);
        // the grid's cosines and sines, one period
        constexpr int bits = 14, period = 1 << bits;
        std::vector<double> wave ((size_t) period);
        for (int i = 0; i < period; ++i) wave[(size_t) i] = std::cos (2.0 * kPi * i / period);
        for (size_t r = 0; r < rows; ++r)
        {
            const double phi = kPi * (double) r / kHalfTurn;
            const double way = phi <= lit ? std::sqrt (D * D + a * a - 2.0 * D * a * std::cos (phi)) : std::sqrt (D * D - a * a) + a * (phi - lit);
            const double farther = std::sqrt (d0 / way);   // the third dimension
            for (size_t m = 0; m < cosines.size(); ++m) cosines[m] = std::cos ((double) m * phi);
            std::vector<double> acc ((size_t) taps, 0.0);
            for (int b = 1; b <= bins; ++b)
            {
                C s = 0.0;
                const auto& t = terms[(size_t) b];
                for (size_t m = 0; m < t.size(); ++m) s += t[m] * cosines[m];
                const double hz = b * kGridHz;
                s = std::conj (s) * farther;
                if (drum.wall > 0.0)
                {
                    // the mass law; half of the sound at most, the mouth being open
                    const C through = 0.5 / C (1.0, kPi * hz * drum.wall / 415.0);
                    s = s * (1.0 - through) + through * (d0 / D) * std::polar (1.0, -2.0 * kPi * hz / kSound * a);
                }
                s = s * 2.0 * std::min (1.0, std::max (0.0, (kTopHz - hz) / (kTopHz - kFadeHz)));
                if (b == 1) for (auto& v : acc) v += 0.5 * std::abs (s);   // the constant term, as the lowest one
                // the angle as a 32-bit fraction of a turn: it wraps by itself
                uint32_t at = (uint32_t) (int64_t) (-hz * kPreTime * 4294967296.0);
                const uint32_t perTap = (uint32_t) (int64_t) (hz / sr * 4294967296.0);
                const double re = s.real(), im = s.imag();
                for (int n = 0; n < taps; ++n, at += perTap)
                    acc[(size_t) n] += re * wave[at >> (32 - bits)] - im * wave[(at - (1u << 30)) >> (32 - bits)];
            }
            const int tail = taps / 5;
            for (int n = 0; n < taps; ++n)
            {
                const int left = taps - n;
                const double w = left < tail ? 0.5 - 0.5 * std::cos (kPi * left / tail) : 1.0;
                plain[r * (size_t) taps + (size_t) n] = (float) (acc[(size_t) n] * w * kGridHz / sr);
            }
        }
        std::vector<std::vector<float>> made (ways.size());
        for (size_t k = 0; k < ways.size(); ++k)
        {
            made[k].resize (plain.size());
            for (size_t r = 0; r < rows; ++r)
            {
                OnePole wall; wall.setLP (ways[k].wallHz, sr);
                for (size_t n = 0; n < (size_t) taps; ++n) made[k][r * (size_t) taps + n] = wall.lp (plain[r * (size_t) taps + n]) * ways[k].gain;
            }
        }
        table = std::make_shared<const std::vector<std::vector<float>>> (std::move (made));
    }

    void filters (double angle) noexcept   // into next[]
    {
        for (int m = 0; m < 2; ++m)
        {
            float* h = next[m].data();
            std::fill (next[m].begin(), next[m].end(), 0.0f);
            for (size_t slot = 0; slot < table->size() * (twin ? 2 : 1); ++slot)
            {
                const size_t k = slot % table->size();
                double p = (angle + turn[m][k]) / (2.0 * kPi) + (slot == k ? 0.0 : 0.5);
                p = 2.0 * std::abs (p - std::floor (p + 0.5)) * kHalfTurn;   // both sides of the drum are alike
                const int r = std::min ((int) p, kHalfTurn - 1);
                const float t = (float) (p - r), u = 1.0f - t;
                const float* A = (*table)[k].data() + (size_t) r * (size_t) taps;
                const float* B = A + taps;
                float* to = h + offsets[k];
                for (int n = 0; n < taps; ++n) to[n] += u * A[n] + t * B[n];
            }
        }
    }

    float dot (const float* h, const float* x) const noexcept   // eight sums side by side, for the compiler's vectors
    {
        float s[8] {};
        int i = 0;
        for (; i + 8 <= length; i += 8) for (int j = 0; j < 8; ++j) s[j] += h[i + j] * x[i + j];
        for (; i < length; ++i) s[0] += h[i] * x[i];
        return (s[0] + s[1]) + (s[2] + s[3]) + (s[4] + s[5]) + (s[6] + s[7]);
    }

    Drum drum;
    double full = 0.0, sr = 0.0;   // the sample rate, and that of the filters' taps
    int apart = 1, row = 0;
    int taps = 0, length = 1, step = 16, pos = 0, count = 0;
    bool started = false, twin = false;
    std::shared_ptr<const std::vector<std::vector<float>>> table;   // per way out: [angle][tap]; a copy of the drum shares it
    std::vector<int> offsets;
    std::vector<double> turn[2];
    std::vector<float> now[2], change[2], next[2], line;
};
} // namespace lowrey::leslie
