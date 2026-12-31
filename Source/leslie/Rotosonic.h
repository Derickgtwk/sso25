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
// Real time: the ways out of the console (LeslieEngine::kPaths) are summed into one filter per microphone for every degree of
// the turn. Every kStep taps the filters are made anew for where the slot is about to be, and the output glides from one filter
// to the next. From 88.2 kHz up the filters keep the taps of 44.1 or 48 kHz, that many samples apart (kTopHz is as far as they go
// anyway). No sound reaches a microphone sooner than about 40 taps, so the output of a whole step can be worked out as it
// begins, through FFTs of kStep points (LeslieFft.h), with nothing delayed: a third of the work of the plain sums. The
// filters are kept as spectra.

#include "LeslieFilters.h"
#include "LeslieFft.h"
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
        const bool other = sampleRate != full;
        if (other)
        {
            full = sampleRate;
            apart = std::max (1, (int) (sampleRate / 44100.0));
            sr = sampleRate / apart;
            makeTable (micDistance);
        }
        if (other || micAngle != mics) { mics = micAngle; makeFilters (nearest, ways); }
        size_t size = 1;
        while (size < (size_t) (apart * (first + (parts + 1) * N))) size <<= 1;
        line.assign (size, 0.0f);
        past.assign ((size_t) (apart * parts * 2 * N), 0.0f);
        for (auto* v : { &now, &next }) v->assign ((size_t) (2 * parts * 2 * N), 0.0f);
        sound.assign ((size_t) (4 * step), 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (line.begin(), line.end(), 0.0f);
        pos = 0; newest = 0; count = 0; started = false;
    }
    // two speakers back to back in the drum, with a slot each, playing the same sound (the Leslie 103's lower drum)
    void setTwin (bool on) noexcept { twin = on; }
    void rest() noexcept { started = false; }   // not played for now: starts from where the drum is when it plays again

    void push (float x) noexcept { pos = (pos + 1) & (line.size() - 1); line[pos] = x; }

    // after push(): what the two microphones hear. 'angle': the slot's now (rad, 0 = the grille); 'perSample': its speed
    void process (double angle, double perSample, float* out) noexcept
    {
        if (! started)
        {
            filters (angle); now.swap (next);
            for (int p = parts - 1; p > 0; --p) listen (p);
            count = 0; started = true;
        }
        if (count == 0)
        {
            filters (angle + perSample * step);
            listen (0);
            play();
        }
        const float* s = sound.data() + 4 * count;
        const float there = (float) count / (float) step;
        for (int m = 0; m < 2; ++m) out[m] = s[m] + (s[2 + m] - s[m]) * there;
        if (++count == step) { count = 0; now.swap (next); }
    }

private:
    using C = std::complex<double>;
    static constexpr double kPi = 3.14159265358979323846, kSound = 343.0;
    static constexpr int kHalfTurn = 180, kTurn = 360;   // table rows from facing the microphone to facing away, and all round
    static constexpr double kPreTime = 8.0 / 48000.0, kTapsTime = 160.0 / 48000.0;
    static constexpr int kStep = 16;                  // taps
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

    // what the microphone hears of the slot at each angle, alone in the open
    void makeTable (double D)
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
        const size_t angles = (size_t) kHalfTurn + 1;
        table.assign (angles * (size_t) taps, 0.0f);
        std::vector<double> cosines (200);
        // the grid's cosines and sines, one period
        constexpr int bits = 14, period = 1 << bits;
        std::vector<double> wave ((size_t) period);
        for (int i = 0; i < period; ++i) wave[(size_t) i] = std::cos (2.0 * kPi * i / period);
        for (size_t r = 0; r < angles; ++r)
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
                table[r * (size_t) taps + (size_t) n] = (float) (acc[(size_t) n] * w * kGridHz / sr);
            }
        }
    }

    // both microphones' filters at every degree of the turn, each way out in its place, as spectra
    void makeFilters (double nearest, const std::vector<Way>& ways)
    {
        std::vector<int> offsets;
        int last = 0;
        first = 1 << 20;
        for (auto& w : ways)
        {
            const int o = (int) std::lround (std::max (0.0, (nearest + w.extra - kPreTime) * sr));
            offsets.push_back (o);
            first = std::min (first, o); last = std::max (last, o + taps);
        }
        N = kStep;
        while (N > first && N > 4) N /= 2;   // (sample rates under 20 kHz)
        step = N * apart;
        parts = (last - first + N - 1) / N;
        fft.prepare (N);
        std::vector<float> made ((size_t) ((kTurn + 1) * 2 * parts * 2 * N)), h ((size_t) (parts * N)), one ((size_t) taps);
        for (int r = 0; r <= kTurn; ++r)
            for (int m = 0; m < 2; ++m)
            {
                std::fill (h.begin(), h.end(), 0.0f);
                for (size_t k = 0; k < ways.size(); ++k)
                {
                    at ((double) r / kTurn + ((m == 0 ? -mics : mics) - ways[k].dir) / (2.0 * kPi), one);
                    OnePole wall; wall.setLP (ways[k].wallHz, sr);
                    for (int n = 0; n < taps; ++n) h[(size_t) (offsets[k] - first + n)] += wall.lp (one[(size_t) n]) * ways[k].gain;
                }
                for (auto& v : h) v /= (float) N;
                for (int p = 0; p < parts; ++p) fft.forward (h.data() + p * N, nullptr, made.data() + ((r * 2 + m) * parts + p) * 2 * N);
            }
        rows = std::make_shared<const std::vector<float>> (std::move (made));
    }

    // the table at any angle (in turns), by a cubic through the four nearest rows; both sides of the drum are alike
    void at (double turns, std::vector<float>& to) const
    {
        const double p = 2.0 * std::abs (turns - std::floor (turns + 0.5)) * kHalfTurn, fl = std::floor (p), t = p - fl;
        const double w[4] = { ((-0.5 * t + 1.0) * t - 0.5) * t, (1.5 * t - 2.5) * t * t + 1.0, ((-1.5 * t + 2.0) * t + 0.5) * t, (0.5 * t - 0.5) * t * t };
        for (int n = 0; n < taps; ++n)
        {
            double s = 0.0;
            for (int k = 0; k < 4; ++k)
            {
                int r = std::abs ((int) fl - 1 + k);
                if (r > kHalfTurn) r = 2 * kHalfTurn - r;
                s += w[k] * table[(size_t) (r * taps + n)];
            }
            to[(size_t) n] = (float) s;
        }
    }

    void filters (double angle) noexcept   // into next
    {
        const int length = 2 * parts * 2 * N;
        for (int slot = 0; slot < (twin ? 2 : 1); ++slot)
        {
            double p = angle / (2.0 * kPi) + 0.5 * slot;
            p = (p - std::floor (p)) * kTurn;
            const int r = std::min ((int) p, kTurn - 1);
            const Four t = Four::all ((float) (p - r)), u = Four::all (1.0f - (float) (p - r));
            const float *A = rows->data() + (size_t) r * (size_t) length, *B = A + length;
            float* to = next.data();
            for (int i = 0; i < length; i += 4)
            {
                Four h = u * Four::load (A + i) + t * Four::load (B + i);
                if (slot == 1) h = h + Four::load (to + i);
                h.store (to + i);
            }
        }
    }

    // the spectra of the input that partition 'back' of the filters meets in the step that begins now, one for each of the
    // samples between two taps
    void listen (int back) noexcept
    {
        newest = newest == 0 ? parts - 1 : newest - 1;
        const size_t mask = line.size() - 1;
        for (int q = 0; q < apart; ++q)
        {
            float x[2 * kStep];
            for (int i = 0; i < 2 * N; ++i) x[i] = line[(pos + (size_t) (q + apart * (i - N - first - back * N))) & mask];
            fft.forward (x, x + N, past.data() + (q * parts + newest) * 2 * N);
        }
    }

    // the whole step's sound: for each microphone through the filter now, and through the next one
    void play() noexcept
    {
        const size_t mic = (size_t) (parts * 2 * N);
        const float* const h[4] = { now.data(), now.data() + mic, next.data(), next.data() + mic };
        for (int q = 0; q < apart; ++q)
        {
            float re[4 * kStep], im[4 * kStep];
            for (int k = 0; k < 4; ++k)
            {
                float real[kStep] {}, imag[kStep] {};
                for (int i = 0; i < N; i += 4)
                {
                    Four rr = Four::all (0.0f), ii = rr, ri = rr, ir = rr;   // four sums, so that none waits for another
                    const float* H = h[k] + i;
                    for (int p = 0, from = newest; p < parts; ++p, H += 2 * N)
                    {
                        const float* X = past.data() + (q * parts + from) * 2 * N + i;
                        const Four xr = Four::load (X), xi = Four::load (X + N), hr = Four::load (H), hi = Four::load (H + N);
                        rr = rr + xr * hr; ii = ii + xi * hi;
                        ri = ri + xr * hi; ir = ir + xi * hr;
                        if (++from == parts) from = 0;
                    }
                    (rr - ii).store (real + i); (ri + ir).store (imag + i);
                }
                for (int i = 0; i < N; ++i) { re[4 * i + k] = real[i]; im[4 * i + k] = imag[i]; }
            }
            fft.inverseLate (re, im);
            for (int i = 0; i < N; ++i) Four::load (im + 4 * i).store (sound.data() + 4 * (q + apart * i));
        }
    }

    Drum drum;
    double full = 0.0, sr = 0.0;   // the sample rate, and that of the filters' taps
    double mics = -1.0;            // the microphones' angle
    int apart = 1, taps = 0, N = kStep, step = kStep;   // step: in samples
    int first = 0, parts = 1;      // the filters' first tap that is not nothing, and their partitions of N taps
    int newest = 0, count = 0;
    size_t pos = 0;
    bool started = false, twin = false;
    RightAngleFft fft;
    std::vector<float> table;                         // [angle][tap]
    std::shared_ptr<const std::vector<float>> rows;   // [degree][microphone][partition]: spectra; a copy of the drum shares them
    std::vector<float> now, next;                     // [microphone][partition]
    std::vector<float> line, past, sound;             // the input, its spectra, and the step's sound
};
} // namespace lowrey::leslie
