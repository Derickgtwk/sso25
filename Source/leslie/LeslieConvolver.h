#pragma once
// Zero-latency convolution of one impulse response, sample by sample, for the Leslie speakers
// (2026-12-12: the owner's Jensen ideal IR). The first kBlock taps are convolved directly; the
// rest in uniform partitions of kBlock taps through FFTs, computed once per kBlock input samples, so
// nothing is delayed. Everything is allocated in prepare();
// process() and reset() allocate nothing.

#include "../AtRest.h"
#include "LeslieFft.h"
#include <cmath>
#include <vector>
#include <algorithm>

namespace lowrey::leslie
{
class Convolver
{
public:
    static constexpr int kBlock = 128;

    // ir at irRate, resampled to sr (windowed sinc, low-passed below the lower Nyquist, gain kept)
    void prepare (const float* ir, int irLen, double irRate, double sr)
    {
        std::vector<float> h;
        if (std::abs (sr - irRate) < 1.0e-6)
            h.assign (ir, ir + irLen);
        else
        {
            const double ratio = irRate / sr;                       // input samples per output sample
            const double cut = std::min (1.0, sr / irRate);         // of the input Nyquist
            const int half = 32;
            const int outLen = (int) std::ceil (irLen / ratio);
            h.assign ((size_t) outLen, 0.0f);
            for (int n = 0; n < outLen; ++n)
            {
                const double t = n * ratio;
                const int c = (int) std::floor (t);
                double acc = 0.0;
                for (int k = c - half + 1; k <= c + half; ++k)
                {
                    if (k < 0 || k >= irLen) continue;
                    const double d = t - k;
                    const double x = 3.14159265358979 * d * cut;
                    const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x;
                    const double w = 0.5 + 0.5 * std::cos (3.14159265358979 * d / (half + 1));   // Hann
                    acc += ir[k] * cut * sinc * w;
                }
                h[(size_t) n] = (float) (acc * ratio);
            }
        }
        length = (int) h.size();
        head.assign ((size_t) kBlock, 0.0f);
        for (int i = 0; i < std::min (kBlock, length); ++i) head[(size_t) (kBlock - 1 - i)] = h[(size_t) i];   // reversed
        parts = std::max (0, (length - kBlock + kBlock - 1) / kBlock);
        fft.prepare (kBlock);
        H.assign ((size_t) (parts * 2 * kBlock), 0.0f);
        for (int p = 0; p < parts; ++p)
        {
            float part[kBlock] {};
            for (int j = 0; j < kBlock && (p + 1) * kBlock + j < length; ++j) part[j] = h[(size_t) ((p + 1) * kBlock + j)] / (float) kBlock;
            fft.forward (part, nullptr, H.data() + p * 2 * kBlock);
        }
        fdl.assign ((size_t) (std::max (1, parts) * 2 * kBlock), 0.0f);
        hist.assign ((size_t) (2 * kBlock), 0.0f);
        for (auto* v : { &seg, &tail, &over }) v->assign ((size_t) kBlock, 0.0f);
        reset();
    }

    void reset() noexcept
    {
        for (auto* v : { &fdl, &hist, &seg, &tail, &over }) std::fill (v->begin(), v->end(), 0.0f);
        pos = 0; hpos = 0; newest = 0;
    }

    int irLength() const noexcept { return length; }

    inline float process (float x) noexcept
    {
        x = atRest (x);
        // the direct head: the last kBlock inputs, newest last
        hist[(size_t) hpos] = x; hist[(size_t) (hpos + kBlock)] = x;
        float y = dot (head.data(), hist.data() + hpos + 1, kBlock);   // oldest .. newest (x)
        if (++hpos == kBlock) hpos = 0;

        y += tail[(size_t) pos];
        seg[(size_t) pos] = x;
        if (++pos == kBlock) { pos = 0; block(); }
        return y;
    }

private:
    // a block of input is complete: its spectrum goes into the delay line, and the partitions give the tail for the next block
    void block() noexcept
    {
        if (parts == 0) return;
        newest = (newest + parts - 1) % parts;
        fft.forward (seg.data(), nullptr, fdl.data() + newest * 2 * kBlock);
        float acc[2 * kBlock] {};
        float *re = acc, *im = acc + kBlock;
        for (int p = 0; p < parts; ++p)
        {
            const float *X = fdl.data() + ((newest + p) % parts) * 2 * kBlock, *Xi = X + kBlock;
            const float *h = H.data() + p * 2 * kBlock, *hi = h + kBlock;
            for (int i = 0; i < kBlock; i += 4)
            {
                const Four a = Four::load (X + i), b = Four::load (Xi + i), c = Four::load (h + i), d = Four::load (hi + i);
                (Four::load (re + i) + a * c - b * d).store (re + i);
                (Four::load (im + i) + a * d + b * c).store (im + i);
            }
        }
        fft.inverse (re, im);
        for (int i = 0; i < kBlock; ++i)
        {
            tail[(size_t) i] = atRest (re[i] + over[(size_t) i]);
            over[(size_t) i] = im[i];   // what runs past the block's end waits for the next one
        }
    }

    RightAngleFft fft;
    std::vector<float> head, hist, seg, tail, over;
    std::vector<float> H, fdl;   // each partition's and each past block's spectrum: kBlock real parts, kBlock imaginary ones
    int length = 0, parts = 0, pos = 0, hpos = 0, newest = 0;
};
} // namespace lowrey::leslie
